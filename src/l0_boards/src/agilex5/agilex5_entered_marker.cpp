// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_entered_marker.h"

#include <dirent.h>
#include <unistd.h>

#include <cerrno>
#include <span>

#include "infra/decimal_text.h"
#include "infra/errno.h"
#include "infra/file_mode.h"
#include "infra/parse_int.h"
#include "infra/prelude.h"
#include "infra/rename_files.h"
#include "os/file_create.h"
#include "os/replace_file.h"
#include "os/small_file.h"
#include "os/sync.h"

namespace mister::boards::agilex5 {

namespace {

constexpr std::string_view kHeader = "de25-entered 1";

struct MarkerSuffix {
    std::string_view text;

    [[nodiscard]] bool ends(std::string_view leaf) const noexcept {
        return leaf.size() > text.size() && leaf.ends_with(text);
    }
};

constexpr MarkerSuffix kEntered{".entered"};
constexpr MarkerSuffix kEntering{".entering"};

[[nodiscard]] std::optional<infra::PathText> marker_path(
    std::string_view dir,
    const hal::CoreName& core,
    MarkerSuffix suffix
) noexcept {
    infra::PathText p;
    if (dir.empty()
        || !p.assign(dir)
        || !p.append("/")
        || !p.append(core.view())
        || !p.append(suffix.text))
        return std::nullopt;
    return p;
}

[[nodiscard]] std::optional<infra::PathText> listed_path(
    const infra::PathText& dir,
    std::string_view leaf
) noexcept {
    infra::PathText p;
    if (dir.view().empty() || !p.assign(dir.view()) || !p.append("/") || !p.append(leaf))
        return std::nullopt;
    return p;
}

class Lines {
public:
    explicit Lines(std::string_view s) noexcept : s_(s) {}

    [[nodiscard]] std::optional<std::string_view> next() noexcept {
        if (at_ >= s_.size())
            return std::nullopt;
        const std::size_t end = s_.find('\n', at_);
        if (end == std::string_view::npos)
            return std::nullopt;
        const std::string_view l = s_.substr(at_, end - at_);
        at_ = end + 1;
        return l;
    }

    [[nodiscard]] bool spent() const noexcept { return at_ == s_.size(); }

private:
    std::string_view s_;
    std::size_t at_ = 0;
};

[[nodiscard]] std::optional<std::string_view> field(
    std::optional<std::string_view> l,
    std::string_view key
) noexcept {
    if (!l
        || l->size() <= key.size() + 1
        || l->substr(0, key.size()) != key
        || (*l)[key.size()] != ' ')
        return std::nullopt;
    return l->substr(key.size() + 1);
}

[[nodiscard]] MarkerFault fault(MarkerStep step, const Error& e) noexcept {
    return MarkerFault{.step = step, .error = e};
}

}

EnteredMarker::Text EnteredMarker::text() const noexcept {
    Text t;
    (void)t.assign(kHeader);
    (void)t.append("\ntoken ");
    (void)t.append(token ? token->text().view() : std::string_view("none"));
    (void)t.append("\nrbf_sha256 ");
    (void)t.append(rbf.text().view());
    (void)t.append("\nlw_map_generation ");
    (void)t.append(map.text().c_str());
    (void)t.append("\n");
    return t;
}

std::optional<EnteredMarker> EnteredMarker::parse(std::string_view s) noexcept {
    Lines lines{s};
    if (lines.next() != std::optional<std::string_view>{kHeader})
        return std::nullopt;
    const auto tok = field(lines.next(), "token");
    const auto sha = field(lines.next(), "rbf_sha256");
    const auto gen = field(lines.next(), "lw_map_generation");
    if (!tok || !sha || !gen || !lines.spent())
        return std::nullopt;
    EnteredMarker m{};
    if (*tok != "none") {
        m.token = LoadToken::parse(*tok);
        if (!m.token)
            return std::nullopt;
    }
    const auto digest = hal::RbfDigest::parse_hex(*sha);
    const auto n = infra::parse_int<std::uint64_t>(*gen);
    const auto map = n ? hal::LwMapGeneration::of(*n) : std::nullopt;
    if (!digest || !map)
        return std::nullopt;
    m.rbf = *digest;
    m.map = *map;
    return m;
}

std::string_view name(MarkerStep s) noexcept {
    switch (s) {
        case MarkerStep::Name:
            return "name";
        case MarkerStep::Write:
            return "write";
        case MarkerStep::SyncDir:
            return "directory sync";
        case MarkerStep::ReadBack:
            return "read-back";
        case MarkerStep::Compare:
            return "compare";
    }
    return "marker";
}

std::expected<void, MarkerFault> write_marker(
    const hal::LoaderDecl& loader,
    const hal::CoreName& core,
    const EnteredMarker& m
) noexcept {
    const auto dest = marker_path(loader.stage_dir, core, kEntered);
    const auto temp = marker_path(loader.stage_dir, core, kEntering);
    const auto dir = [&]() -> std::optional<infra::PathText> {
        infra::PathText p;
        if (!p.assign(loader.stage_dir))
            return std::nullopt;
        return p;
    }();
    if (!dest || !temp || !dir)
        return std::unexpected(fault(MarkerStep::Name, Error{Errc::bad_format, ERR_SITE(), 0}));
    const auto cleanup = [&] {
        (void)::unlink(dest->c_str());
    };
    const EnteredMarker::Text text = m.text();
    if (auto w = os::replace_file(
            infra::RenameFiles{.tmp = temp->view(), .dest = dest->view()},
            text.view(),
            infra::kPrivateFileMode,
            os::ReplaceSync::File
        );
        !w) {
        cleanup();
        return std::unexpected(fault(MarkerStep::Write, w.error()));
    }
    auto d = os::open_existing(dir->c_str(), os::OpenFlags::read_only());
    if (!d) {
        cleanup();
        return std::unexpected(fault(MarkerStep::SyncDir, d.error().refusal(Errc::os, ERR_SITE())));
    }
    if (auto s = os::sync(*d, os::SyncKind::All); !s) {
        cleanup();
        return std::unexpected(fault(MarkerStep::SyncDir, s.error()));
    }
    std::array<char, EnteredMarker::kTextMax> buf{};
    const auto back = os::read_small_file(dest->c_str(), std::span<char>(buf));
    if (!back) {
        cleanup();
        return std::unexpected(fault(MarkerStep::ReadBack, back.error()));
    }
    const auto parsed = EnteredMarker::parse(std::string_view(back->data(), back->size()));
    if (!parsed || !(*parsed == m)) {
        cleanup();
        return std::unexpected(fault(MarkerStep::Compare, Error{Errc::bad_format, ERR_SITE(), 0}));
    }
    return {};
}

MarkerScan scan_markers(const hal::LoaderDecl& loader) noexcept {
    MarkerScan scan;
    infra::PathText dir;
    if (!dir.assign(loader.stage_dir))
        return scan;
    DIR* const d = ::opendir(dir.c_str());
    if (d == nullptr)
        return scan;
    bool overflow = false;
    bool read_whole = true;
    for (;;) {

        errno = 0;
        const dirent* const e = ::readdir(d);
        if (e == nullptr) {
            read_whole = errno == 0;
            break;
        }
        const std::string_view leaf{e->d_name};
        const auto full = listed_path(dir, leaf);
        if (!full) {
            overflow = true;
            continue;
        }
        if (kEntering.ends(leaf)) {
            (void)::unlink(full->c_str());
            continue;
        }
        if (!kEntered.ends(leaf))
            continue;
        MarkerScan::Found* const slot = scan.next_();
        if (slot == nullptr) {
            overflow = true;
            continue;
        }
        MarkerScan::Found& f = *slot;
        f.path = *full;
        std::array<char, EnteredMarker::kTextMax> buf{};
        const auto got = os::read_small_file(full->c_str(), std::span<char>(buf));
        if (got && got->size() < buf.size())
            f.marker = EnteredMarker::parse(std::string_view(got->data(), got->size()));
    }
    (void)::closedir(d);
    scan.scanned = read_whole && !overflow;
    return scan;
}

[[nodiscard]] Ex<void> remove_marker(const infra::PathText& path) noexcept {
    if (::unlink(path.c_str()) == 0 || errno == ENOENT)
        return {};
    return std::unexpected(infra::Errno{errno}.refusal(Errc::os, ERR_SITE()));
}

[[nodiscard]] Ex<void> remove_marker(
    const hal::LoaderDecl& loader,
    const hal::CoreName& core
) noexcept {
    const auto dest = marker_path(loader.stage_dir, core, kEntered);
    if (!dest)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    return remove_marker(*dest);
}

}
