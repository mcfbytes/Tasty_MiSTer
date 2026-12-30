// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_programmer.h"

#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdio>

#include "infra/byte_view.h"
#include "infra/file_mode.h"
#include "infra/parse_int.h"
#include "infra/path_text.h"
#include "infra/prelude.h"
#include "boards/agilex5/agilex5_manifest.h"
#include "boards/agilex5/agilex5_settled_load.h"
#include "boards/agilex5/agilex5_shell.h"
#include "hal/hps_io_hash.h"
#include "os/file_create.h"
#include "os/positioned_io.h"
#include "os/small_file.h"
#include "os/write_all.h"

namespace mister::boards::agilex5 {

namespace {

[[nodiscard]] std::optional<infra::PathText> path_of(std::string_view view) noexcept {
    infra::PathText p;
    if (view.empty() || !p.assign(view))
        return std::nullopt;
    return p;
}

[[nodiscard]] bool present(std::string_view view) noexcept {
    const auto p = path_of(view);
    return p && ::access(p->c_str(), F_OK) == 0;
}

[[nodiscard]] std::optional<infra::PathText> staged_path(const hal::LoaderDecl& l) noexcept {
    auto p = path_of(l.stage_dir);
    if (!p || !p->append("/") || !p->append(Programmer::kStagedName))
        return std::nullopt;
    return p;
}

[[nodiscard]] std::string_view misc_device_of(std::string_view trigger) noexcept {
    const std::size_t leaf = trigger.rfind('/');
    if (leaf == std::string_view::npos || leaf == 0)
        return "loader";
    const std::size_t dir = trigger.rfind('/', leaf - 1);
    return dir == std::string_view::npos ? trigger.substr(0, leaf)
                                         : trigger.substr(dir + 1, leaf - dir - 1);
}

[[nodiscard]] Ex<std::optional<hal::HpsIoHash>> hash_in(
    const UniqueFd& image,
    const hal::BaseGeneration& g
) noexcept {
    std::array<std::byte, hal::HpsIoHash::kBytes> raw{};
    const auto got = os::pread_at(image, raw, g.hash_at);
    if (!got)
        return std::unexpected(got.error());
    if (!got->covers(std::span<std::byte>(raw)))
        return std::nullopt;
    return hal::HpsIoHash::of(raw);
}

template <class ReadHash>
[[nodiscard]] Ex<const hal::BaseGeneration*> judge_base(
    std::span<const hal::BaseGeneration> generations,
    const char* what,
    ReadHash read
) noexcept {
    for (const hal::BaseGeneration& g : generations) {
        const auto found = read(g);
        if (found && *found && **found == g.hps_io)
            return &g;
    }
    for (const hal::BaseGeneration& g : generations) {
        const auto build = path_of(g.quartus_build);
        const char* const label = build ? build->c_str() : "a base generation";
        const auto found = read(g);
        if (!found) {
            std::fprintf(
                stderr,
                "agilex5: %s refused: its HPS IO hash for %s could not be read\n",
                what,
                label
            );
            return std::unexpected(
                found.error().os_errno().refusal(Errc::base_mismatch, ERR_SITE())
            );
        }
        if (!*found) {
            std::fprintf(
                stderr,
                "agilex5: %s refused: too short to carry the HPS IO hash for %s, which "
                "expects %s\n",
                what,
                label,
                g.hps_io.text().c_str()
            );
            continue;
        }
        std::fprintf(
            stderr,
            "agilex5: %s refused: HPS IO hash %s does not match the base image (%s expects %s)\n",
            what,
            (*found)->text().c_str(),
            label,
            g.hps_io.text().c_str()
        );
    }
    if (generations.empty())
        std::fprintf(
            stderr,
            "agilex5: %s refused: the board row accepts no base generation\n",
            what
        );
    return std::unexpected(Error{Errc::base_mismatch, ERR_SITE(), 0});
}

[[nodiscard]] std::unexpected<Error> refuse_core(
    Errc code,
    infra::ErrorSite site,
    const char* why,
    std::uint32_t detail = 0
) noexcept {
    std::fprintf(stderr, "agilex5: core refused: %s\n", why);
    return std::unexpected(Error{code, site, detail});
}

}

Error load_error(infra::Errno e) noexcept {
    if (e == infra::Errno{EBUSY})
        return e.refusal(Errc::busy, ERR_SITE());
    if (e == infra::Errno{ENODEV})
        return e.refusal(Errc::dt_missing, ERR_SITE());
    if (e == infra::Errno{ENOENT})
        return e.refusal(Errc::not_found, ERR_SITE());

    return e.refusal(Errc::core_load, ERR_SITE());
}

Programmer::Programmer(const hal::LoaderDecl& loader, const os::IClock& clock) noexcept
    : loader_(loader),
      clock_(clock) {}

Programmer::~Programmer() {
    drop_staged_();
}

Programmer::LoadRecord Programmer::load_record() const noexcept {
    return record_;
}

std::optional<std::string_view> Programmer::probe() const noexcept {
    for (const std::string_view p : {loader_.trigger, loader_.state, loader_.stage_dir}) {
        if (!present(p))
            return p;
    }
    return std::nullopt;
}

void Programmer::report_missing(std::string_view missing) const noexcept {
    const auto named = path_of(missing);
    const char* const text = named ? named->c_str() : "a loader path";
    if (missing == loader_.stage_dir) {
        std::fprintf(
            stderr,
            "agilex5: %s is missing; the image's init creates it and points "
            "firmware_class.path at it\n",
            text
        );
    } else if (missing == loader_.trigger) {
        const auto device = path_of(misc_device_of(loader_.trigger));
        std::fprintf(
            stderr,
            "agilex5: %s is missing; the %s module is not loaded\n",
            text,
            device ? device->c_str() : "loader"
        );
    } else {
        std::fprintf(stderr, "agilex5: %s is missing; no fpga manager is registered\n", text);
    }
}

Ex<bool> Programmer::program_begin() {
    TASTY_SEAT_BODY(Programmer);
    record_.loaded = false;
    drop_staged_();

    if (const auto missing = probe()) {
        report_missing(*missing);
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
    }
    const auto path = staged_path(loader_);
    if (!path)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    auto fd = os::open_created(
        path->c_str(),
        os::OpenFlags::write_only().creating().truncating(),
        infra::kPrivateFileMode
    );
    if (!fd)
        return std::unexpected(fd.error().refusal(Errc::os, ERR_SITE()));
    staged_.emplace(std::move(*fd));
    staged_file_ours_ = true;
    return true;
}

Ex<void> Programmer::program_chunk(std::span<const std::byte> chunk) {
    TASTY_SEAT_BODY(Programmer);
    if (!staged_)
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    if (auto r = os::write_all(*staged_, chunk); !r) {
        drop_staged_();
        return std::unexpected(r.error());
    }
    return {};
}

Ex<bool> Programmer::program_end() {
    TASTY_SEAT_BODY(Programmer);
    if (!staged_)
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    staged_.reset();

    if (auto base = check_base_(); !base) {
        drop_staged_();
        return std::unexpected(base.error());
    }

    const TokenRead before = read_token(loader_);

    Ex<void> wrote = std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    if (const auto trigger = path_of(loader_.trigger)) {
        wrote = os::write_small_file(trigger->c_str(), kStagedName);
    }
    Ex<bool> verdict = true;
    if (!wrote && wrote.error().code != Errc::os) {
        verdict = std::unexpected(wrote.error());
    } else if (!wrote && !present(loader_.trigger)) {
        report_missing(loader_.trigger);
        verdict = std::unexpected(wrote.error().os_errno().refusal(Errc::dt_missing, ERR_SITE()));
    } else if (!wrote) {
        const Error refused = load_error(wrote.error().os_errno());
        if (refused.code == Errc::not_found)
            report_staging_unavailable_();
        verdict = std::unexpected(refused);
    } else if (!state_operating_()) {
        verdict = std::unexpected(Error{Errc::core_load, ERR_SITE(), 0});
    } else {
        record_ = LoadRecord{
            .loaded = true,
            .emptied = false,
            .at = clock_.now(),
            .token = TokenReads{.before = before, .after = read_token(loader_)}.own_load()
        };
    }
    if (!verdict)
        record_.emptied = true;
    drop_staged_();
    return verdict;
}

Ex<bool> Programmer::program_step() {
    TASTY_SEAT_BODY(Programmer);
    return true;
}

Ex<void> Programmer::adopt_boot_load() {
    TASTY_SEAT_BODY(Programmer);
    const CoreWitness witness = core_witness(loader_, read_state(loader_));
    if (record_.loaded
        || record_.emptied
        || !boot_core_loaded(loader_)
        || witness == CoreWitness::None)
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});

    const auto token = read_token(loader_).value();
    if (!token || token->count != LoadCount{})
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    if (witness == CoreWitness::BootCoreUnknown)
        report_unknown_state(loader_);
    record_ = LoadRecord{
        .loaded = true,
        .emptied = false,
        .at = os::RawMonotonicClock::time_point{},
        .token = token
    };
    return {};
}

bool Programmer::programmed() const {
    TASTY_SEAT_BODY(Programmer);
    return record_.loaded && !record_.emptied && holds_a_core(loader_, read_state(loader_));
}

void Programmer::report_staging_unavailable_() const noexcept {
    const auto dir = path_of(loader_.stage_dir);
    const auto name = path_of(kStagedName);
    std::fprintf(
        stderr,
        "agilex5: staging unavailable: the loader found no %s, so firmware_class.path "
        "is not %s\n",
        name ? name->c_str() : "staged core",
        dir ? dir->c_str() : "the stage directory"
    );
}

Ex<void> Programmer::refuse_unpaired_base_() const noexcept {
    if (base_paired_at_boot(loader_))
        return {};
    std::fprintf(
        stderr,
        "agilex5: core refused: the command line lacks %.*s, so the running base image "
        "is not known to pair with any core\n",
        static_cast<int>(loader_.boot_core_word.size()),
        loader_.boot_core_word.data()
    );
    return std::unexpected(Error{Errc::base_mismatch, ERR_SITE(), 0});
}

Ex<void> Programmer::check_base_() const noexcept {
    if (auto paired = refuse_unpaired_base_(); !paired)
        return paired;
    const auto path = staged_path(loader_);
    if (!path)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    auto image = os::open_existing(path->c_str(), os::OpenFlags::read_only());
    if (!image) {
        std::fprintf(
            stderr,
            "agilex5: the staged core could not be read back for its HPS IO hash\n"
        );
        return std::unexpected(image.error().refusal(Errc::base_mismatch, ERR_SITE()));
    }
    const auto judged = judge_base(
        loader_.generations,
        "core",
        [&image](const hal::BaseGeneration& g) { return hash_in(*image, g); }
    );
    if (!judged)
        return std::unexpected(judged.error());
    return {};
}

Ex<hal::EntryVerdict> Programmer::admit(hal::ISourceImage& source) {
    TASTY_SEAT_BODY(Programmer);
    if (auto paired = refuse_unpaired_base_(); !paired)
        return std::unexpected(paired.error());
    bool hash_read = false;
    const auto matched = judge_base(
        loader_.generations,
        "core",
        [&source, &hash_read](const hal::BaseGeneration& g) -> Ex<std::optional<hal::HpsIoHash>> {
            std::array<std::byte, hal::HpsIoHash::kBytes> raw{};
            const auto got = source.read_at(g.hash_at, raw);
            if (!got)
                return std::unexpected(got.error());
            if (got->size() < raw.size())
                return std::nullopt;
            hash_read = true;
            return hal::HpsIoHash::of(raw);
        }
    );
    if (!matched) {
        if (hash_read)
            return std::unexpected(matched.error());

        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), matched.error().detail});
    }

    std::array<std::byte, CoreManifest::kMaxBytes + 1> buf{};
    const auto bytes = source.read_manifest(buf);
    if (!bytes && bytes.error().code == Errc::not_found)
        return refuse_core(Errc::manifest_missing, ERR_SITE(), "no manifest");
    if (!bytes)
        return refuse_core(
            Errc::manifest_unusable,
            ERR_SITE(),
            "the manifest could not be read",
            bytes.error().detail
        );
    const auto m = CoreManifest::parse(infra::as_text(*bytes));
    if (!m)
        return refuse_core(Errc::manifest_unusable, ERR_SITE(), "the manifest is unparsable");
    if (!(m->hps_io == (*matched)->hps_io) || !(m->hash_at == (*matched)->hash_at))
        return refuse_core(
            Errc::base_mismatch,
            ERR_SITE(),
            "base_generation is not the file's own"
        );
    if (!map_of(kShellMaps, m->map)
        || !(m->shell == ManifestMap::kShell)
        || !(m->pair == ManifestMap::kPair)
        || !(m->window == ManifestMap::kWindow)
        || !(m->window_size == ManifestMap::kWindowSize))
        return refuse_core(
            Errc::manifest_unknown_map,
            ERR_SITE(),
            "an LW map generation this host does not know"
        );
    const auto digest = source.digest();
    if (!digest)
        return std::unexpected(digest.error());
    if (!(*digest == m->rbf))
        return refuse_core(Errc::manifest_mismatch, ERR_SITE(), "rbf_sha256 is not the file's");
    return hal::EntryVerdict::enter(
        {.base = **matched, .map = m->map, .refclk = m->refclk, .rbf = m->rbf, .core = m->core}
    );
}

void Programmer::program_abort() noexcept {
    TASTY_SEAT_BODY(Programmer);
    drop_staged_();
}

bool Programmer::state_operating_() const noexcept {
    const auto state = path_of(loader_.state);
    if (!state)
        return false;
    std::array<char, 32> buf{};
    const auto got = os::read_small_file(state->c_str(), std::span<char>(buf));
    if (!got || got->size() >= buf.size())
        return false;
    return infra::trim_line_end(infra::as_text(*got)) == kOperating;
}

void Programmer::drop_staged_() noexcept {
    staged_.reset();
    if (!staged_file_ours_)
        return;
    staged_file_ours_ = false;
    if (const auto path = staged_path(loader_))
        (void)::unlink(path->c_str());
}

}
