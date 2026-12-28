// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/tas/psx_bk2_format.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "cores/tas/bk2_column.h"
#include "cores/tas/bk2_columns.h"
#include "cores/tas/bk2_log.h"
#include "cores/tas/bk2_text.h"
#include "cores/tas/movie_archive.h"
#include "cores/tas/movie_refusal.h"
#include "cores/tas/movie_rerecord_count.h"
#include "cores/tas/psx_disc_key.h"
#include "infra/ascii.h"
#include "infra/parse_int.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/disc/chd_source.h"
#include "svc/file.h"
#include "svc/types.h"
#include "svc/vfs.h"

namespace mister::cores::tas {

using infra::ieq;

namespace {

using CR = MovieRefusal;
using MovieEmu = PsxMovieCodec::Emu;

constexpr proto::FileSize kCueMax{64 * 1024};
constexpr MovieRevision kReadVersion{2};

std::optional<Bk2Column> column_of(std::string_view name) {
    if (name == "Disc Select" || name == "Disk Index")
        return Bk2Column::disc_index();
    if (name == "Open" || name == "Close" || name == "Open Tray" || name == "Close Tray")
        return Bk2Column::tray();
    if (name == "Reset")
        return Bk2Column::reset();
    if (name == "Power")
        return Bk2Column::power();
    const auto pad = bk2_pad_name(name);

    if (!pad || pad->port != svc::kPlayers.front())
        return std::nullopt;
    for (const PsxMovieCodec::Button& b : PsxMovieCodec::kButtons) {
        if (pad->name == b.octoshock || pad->name == b.nymashock)
            return Bk2Column::pad(svc::kPlayers.front(), b.bit);
    }
    return std::nullopt;
}

std::optional<MovieFacts> read_log_key(std::string_view key, MovieFacts f) {
    f.columns = Bk2Columns{};
    proto::JoyMask bits{};
    while (!key.empty()) {
        const std::size_t end = key.find_first_of("|#");
        const std::string_view name = key.substr(0, end);
        key.remove_prefix(end == std::string_view::npos ? key.size() : end + 1);
        if (name.empty())
            continue;
        const auto c = column_of(name);
        if (!c)
            return std::nullopt;
        if (const auto cell = c->pad_cell()) {
            if (bits.any(cell->bit.mask()))
                return std::nullopt;
            bits = bits.with(cell->bit.mask());
        }
        const auto next = f.columns.append(*c);
        if (!next)
            return std::nullopt;
        f.columns = *next;
    }
    if (bits != PsxMovieCodec::kPadBitMask)
        return std::nullopt;
    return f;
}

[[nodiscard]] Ex<IMovieFormat::DigestSource> chd_digest_source(
    const svc::Vfs& vfs,
    std::string_view rom
) {
    auto f = vfs.open(rom, svc::OpenMode::Read);
    if (!f)
        return std::unexpected(f.error());
    auto chd = svc::disc::open_chd(std::move(*f));
    if (!chd)
        return std::unexpected(PsxDiscKey::chd_open_error(chd.error()));
    auto key = PsxDiscKey::chd_key(**chd);
    if (!key)
        return std::unexpected(key.error());
    return IMovieFormat::DigestSource{
        .file = std::string(rom),
        .span = {},
        .prefix = std::move(*key)
    };
}

}

infra::OptRef<const MovieArchiveFormat> PsxBk2Format::archive() const noexcept {
    return infra::OptRef<const MovieArchiveFormat>{kBk2Archive};
}

bool PsxBk2Format::starts_log(std::string_view line) const noexcept {
    return bk2_starts_log(line);
}

bool PsxBk2Format::ends_log(std::string_view line) const noexcept {
    return bk2_ends_log(line);
}

Ex<MovieFacts> PsxBk2Format::header_line(
    std::string_view line,
    const MovieFacts& so_far
) const noexcept {
    MovieFacts f = so_far;
    Layout l = f.layout.view_as<Layout>();
    const auto read = bk2_read_line(line);
    if (!read)
        return std::unexpected(read.error());
    const Bk2Line& ln = *read;
    switch (ln.kind) {
        case Bk2Line::Kind::Blank:
        case Bk2Line::Kind::Long:
            return f;
        case Bk2Line::Kind::LogKey: {
            const auto k = read_log_key(ln.value, f);
            if (!k)
                return std::unexpected(movie_refusal(CR::PortType, ERR_SITE()));
            f = *k;
            f.ports = svc::PlayerMask{}.with(svc::kPlayers[0]);
            l.log_key = true;
            f.layout = FormatLayout::of(l.bits());
            return f;
        }
        case Bk2Line::Kind::Pair:
            break;
    }
    const std::string_view key = ln.key;
    const std::string_view val = ln.value;
    if (key == "MovieVersion") {
        if (!bk2_version_ok(val))
            return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
        f.version = kReadVersion;
    } else if (key == "Platform") {
        if (val != kPlatformName)
            return std::unexpected(movie_refusal(CR::System, ERR_SITE()));
        l.platform = true;
    } else if (key == "Core") {

        if (val == "Octoshock") {
            l.emu = MovieEmu::Octoshock;
        } else if (val == "Nymashock") {
            l.emu = MovieEmu::Nymashock;
        } else {
            return std::unexpected(movie_refusal(CR::System, ERR_SITE()));
        }
    } else if (key == "SHA1") {

        const auto d = parse_hex_digest(val, DigestKind::Crc32);
        if (!d)
            return std::unexpected(movie_refusal(CR::Checksum, ERR_SITE()));
        f.digest = *d;
    } else if (const auto region = infra::strip_prefix(key, {"PSX_Firmware_"})) {
        static constexpr std::string_view kRegions = "UJE";
        const std::size_t code = region->size() == 1 ? kRegions.find(region->front())
                                                     : std::string_view::npos;
        const auto d = parse_hex_digest(val, DigestKind::Sha1);
        if (code == std::string_view::npos || !d || f.firmware)
            return std::unexpected(movie_refusal(CR::Checksum, ERR_SITE()));
        f.firmware = *d;
        l.firmware_region = PsxMovieCodec::kRegionByCode[code + 1];
        f.region = *region == "E" ? MovieRegion::Pal : MovieRegion::Ntsc;
    } else if (const auto setting = infra::strip_prefix(key, {"SyncSettings."})) {
        const std::string_view k = infra::strip_prefix(*setting, {"o."}).value_or(*setting);
        const auto index = [](std::string_view tail) {
            return tail.size() <= 1 ? infra::parse_int<std::uint32_t>(tail) : std::nullopt;
        };
        if (const auto pad = infra::strip_prefix(k, {"FIOConfig.Devices8."})) {
            constexpr std::size_t kDeviceDigits = 2;

            const auto n = index(*pad);
            const auto v = val.size() <= kDeviceDigits ? infra::parse_int<std::uint32_t>(val)
                                                       : std::nullopt;
            if (!n || !v || *v != (*n == 0 ? 1u : 0u))
                return std::unexpected(movie_refusal(CR::PortType, ERR_SITE()));
            if (*n == 0)
                l.pad_digital = true;
        } else if (const auto card = infra::strip_prefix(k, {"FIOConfig.Memcards."})) {
            const auto n = index(*card);
            const auto b = bk2_boolean(val);
            if (!n || !b)
                return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
            if (*b)
                return std::unexpected(movie_refusal(CR::Setting, ERR_SITE()));
            if (*n == 0)
                l.card_off = true;
        } else if (k.starts_with("FIOConfig.Multitaps.")) {
            const auto b = bk2_boolean(val);
            if (!b)
                return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
            if (*b)
                return std::unexpected(movie_refusal(CR::Multitap, ERR_SITE()));
        } else if (const auto port = infra::strip_prefix(k, {"PortDevices."})) {

            const auto n = index(*port);
            if (!n)
                return std::unexpected(movie_refusal(CR::PortType, ERR_SITE()));
            if (!ieq(val, *n == 0 ? "gamepad" : "none"))
                return std::unexpected(movie_refusal(CR::PortType, ERR_SITE()));
            if (*n == 0)
                l.pad_digital = true;
        } else if (k == "MednafenValues.psx.input.port1.memcard") {

            if (val != "0")
                return std::unexpected(movie_refusal(CR::Setting, ERR_SITE()));
            l.card_off = true;
        } else if (k.starts_with("MednafenValues.psx.input.pport") && k.ends_with(".multitap")) {
            if (val != "0")
                return std::unexpected(movie_refusal(CR::Multitap, ERR_SITE()));
        }
    }
    if (const auto n = rerecord_count(key, val))
        f.rerecords = n;
    f.layout = FormatLayout::of(l.bits());
    return f;
}

Ex<void> PsxBk2Format::finish_header(const MovieFacts& f) const noexcept {
    const Layout l = f.layout.view_as<Layout>();
    if (f.version != kReadVersion || !l.platform || l.emu == MovieEmu::None)
        return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
    if (!l.log_key || !l.pad_digital)
        return std::unexpected(movie_refusal(CR::PortType, ERR_SITE()));
    if (!l.card_off)
        return std::unexpected(movie_refusal(CR::Setting, ERR_SITE()));
    if (!f.digest || !f.firmware)
        return std::unexpected(movie_refusal(CR::Checksum, ERR_SITE()));
    return {};
}

Ex<MovieFrame> PsxBk2Format::frame(std::string_view line, const MovieFacts& f) const noexcept {
    return bk2_decode_flat(line, f);
}

Ex<IMovieFormat::DigestSource> PsxBk2Format::digest_source(
    const svc::Vfs& vfs,
    std::string_view rom
) const {
    if (infra::iends_with(rom, ".chd"))
        return chd_digest_source(vfs, rom);
    if (!infra::iends_with(rom, ".cue"))
        return std::unexpected(movie_refusal(CR::Disk, ERR_SITE()));
    auto cue = vfs.open(rom, svc::OpenMode::Read);
    if (!cue)
        return std::unexpected(cue.error());
    const auto size = (*cue)->size();
    if (!size)
        return std::unexpected(size.error());
    if (*size > kCueMax)
        return std::unexpected(movie_refusal(CR::Disk, ERR_SITE()));
    std::string text = size->zeroed<std::string>();
    const auto got = (*cue)->read_at(
        proto::kFileStart,
        std::as_writable_bytes(std::span<char>(text))
    );
    if (!got)
        return std::unexpected(got.error());
    proto::FileSize::of(*got).resize_in(text);
    const auto files = PsxDiscKey::cue_files(text);
    if (!files)
        return std::unexpected(files.error());
    const std::string dir(infra::dir_prefix(rom));
    std::vector<proto::FileSize> sizes;
    for (const std::string& name : *files) {
        auto f = vfs.open(dir + name, svc::OpenMode::Read);
        if (!f)
            return std::unexpected(f.error());
        const auto s = (*f)->size();
        if (!s)
            return std::unexpected(s.error());
        sizes.push_back(*s);
    }
    auto prefix = PsxDiscKey::toc_prefix(text, sizes);
    if (!prefix)
        return std::unexpected(prefix.error());
    return DigestSource{
        .file = dir + files->front(),
        .span = {.offset = {}, .length = PsxDiscKey::key_bytes()},
        .prefix = std::move(*prefix)
    };
}

}
