// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/tas/megadrive_bk2_format.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>

#include "cores/tas/bk2_log.h"
#include "cores/tas/bk2_text.h"
#include "cores/tas/copier_header.h"
#include "cores/tas/movie_archive.h"
#include "cores/tas/movie_refusal.h"
#include "cores/tas/movie_rerecord_count.h"
#include "infra/ascii.h"
#include "infra/parse_int.h"
#include "infra/prelude.h"
#include "svc/types.h"

namespace mister::cores::tas {
namespace {

using CR = MovieRefusal;
using Pad = MegaDriveMovieCodec::Pad;
using Sys = MegaDriveMovieCodec::Sys;
using Layout = MegaDriveMovieCodec::Layout;
using GpgxRegion = MegaDriveMovieCodec::Layout::GpgxRegion;

constexpr MovieRevision kBizHawkRevision{2};

[[nodiscard]] Ex<GpgxRegion> gpgx_region(std::string_view v) {
    constexpr std::size_t kGpgxRegionDigits = 1;
    constexpr std::size_t kJapanPal = 4;
    static constexpr std::array<std::string_view, kJapanPal + 1>
        kNames{"Autodetect", "USA", "Europe", "Japan_NTSC", "Japan_PAL"};
    static constexpr std::array<GpgxRegion, kJapanPal>
        kRegions{GpgxRegion::Auto, GpgxRegion::Usa, GpgxRegion::Europe, GpgxRegion::JapanNtsc};
    std::optional<std::size_t> code = v.size() <= kGpgxRegionDigits
        ? infra::parse_int<std::uint32_t>(v)
        : std::nullopt;
    for (std::size_t i = 0; !code && i < kNames.size(); ++i)
        if (infra::ieq(v, kNames[i]))
            code = i;
    if (!code || *code > kJapanPal)
        return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
    if (*code == kJapanPal)
        return std::unexpected(movie_refusal(CR::Setting, ERR_SITE()));
    return kRegions[*code];
}

struct Group {
    Pad pad = Pad::None;
    bool reset_first = false;
};

std::optional<Group> read_group(std::string_view g, unsigned player) {
    constexpr std::size_t kPrefixBytes = 3;
    constexpr std::size_t kThreeButtonBits = 8;
    constexpr std::size_t kSixButtonBits = 12;
    constexpr std::size_t kSystemGroupBits = 2;
    std::array<std::string_view, kSixButtonBits> names{};
    std::size_t n = 0;
    while (!g.empty()) {
        const std::size_t bar = g.find('|');
        if (bar == std::string_view::npos || n == names.size())
            return std::nullopt;
        names[n++] = g.substr(0, bar);
        g.remove_prefix(bar + 1);
    }
    if (n == kSystemGroupBits
        && ((names[0] == "Power" && names[1] == "Reset")
            || (names[0] == "Reset" && names[1] == "Power"))) {
        return Group{.pad = Pad::None, .reset_first = names[0] == "Reset"};
    }
    if (n != kThreeButtonBits && n != kSixButtonBits)
        return std::nullopt;
    const char prefix[kPrefixBytes] = {'P', static_cast<char>('0' + player), ' '};
    for (std::size_t i = 0; i < n; ++i) {
        const std::string_view name = names[i];
        if (!name.starts_with(std::string_view(prefix, kPrefixBytes)))
            return std::nullopt;
        if (name.substr(kPrefixBytes) != MegaDriveBk2Format::kPadNames[i].name)
            return std::nullopt;
    }
    return Group{.pad = n == kSixButtonBits ? Pad::Six : Pad::Three, .reset_first = false};
}

std::optional<Layout> read_log_key(std::string_view key, Layout l) {
    constexpr unsigned kMultitapFirstPlayer = 1;
    constexpr unsigned kMaxPlayers = 2;
    if (key.empty() || key.front() != '#')
        return std::nullopt;
    key.remove_prefix(1);
    l.p1 = l.p2 = Pad::None;
    l.sys = Sys::None;
    l.reset_first = false;
    unsigned group = 0, player = kMultitapFirstPlayer;
    while (true) {
        const std::size_t hash = key.find('#');
        const std::string_view g = key.substr(0, hash);
        const auto gr = read_group(g, player);
        if (!gr)
            return std::nullopt;
        if (gr->pad == Pad::None) {
            if (l.sys != Sys::None || (group != 0 && hash != std::string_view::npos))
                return std::nullopt;
            l.sys = group == 0 ? Sys::First : Sys::Last;
            l.reset_first = gr->reset_first;
        } else {
            if (player > kMaxPlayers)
                return std::nullopt;
            (player == kMultitapFirstPlayer ? l.p1 : l.p2) = gr->pad;
            ++player;
        }
        ++group;
        if (hash == std::string_view::npos)
            break;
        key.remove_prefix(hash + 1);
    }
    if (l.p1 == Pad::None)
        return std::nullopt;
    return l;
}

using LogGroup = std::optional<Pad>;

}

infra::OptRef<const MovieArchiveFormat> MegaDriveBk2Format::archive() const noexcept {
    return infra::OptRef<const MovieArchiveFormat>{kBk2Archive};
}

bool MegaDriveBk2Format::starts_log(std::string_view line) const noexcept {
    return bk2_starts_log(line);
}

bool MegaDriveBk2Format::ends_log(std::string_view line) const noexcept {
    return bk2_ends_log(line);
}

Ex<MovieFacts> MegaDriveBk2Format::header_line(
    std::string_view line,
    const MovieFacts& so_far
) const noexcept {
    constexpr std::size_t kGpgxRegionDigits = 1;
    constexpr std::size_t kFlagDigits = 3;
    constexpr std::uint32_t kFlagsMax = 0xFF;
    constexpr std::uint32_t kGmvFlagSavestate = 0x40;
    constexpr std::uint32_t kGmvFlagMultitap = 0x20;
    constexpr std::uint32_t kGmvFlagPal = 0x80;
    constexpr unsigned kDigitsGmvVersion = 3;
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
            const auto k = read_log_key(ln.value, l);
            if (!k || (l.gmv && k->sys != Sys::None))
                return std::unexpected(movie_refusal(CR::PortType, ERR_SITE()));
            l = *k;
            svc::PlayerMask ports{};
            if (l.p1 != Pad::None)
                ports = ports.with(svc::kPlayers[0]);
            if (l.p2 != Pad::None)
                ports = ports.with(svc::kPlayers[1]);
            f.ports = ports;
            f.layout = FormatLayout::of(l.bits());
            return f;
        }
        case Bk2Line::Kind::Pair:
            break;
    }
    const std::string_view key = ln.key;
    const std::string_view val = ln.value;
    const auto set_region = [&] {
        const bool pal = l.region == GpgxRegion::Europe
            || (l.region == GpgxRegion::Auto && l.pal_key);
        f.region = pal ? MovieRegion::Pal : MovieRegion::Ntsc;
    };

    const bool gmv_key = key.starts_with("Gmv");
    if (gmv_key != l.gmv && (key != "GmvVersion" || !f.version.unset() || l.bits() != 0))
        return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
    if (key == "MovieVersion") {
        if (!bk2_version_ok(val))
            return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
        f.version = kBizHawkRevision;
    } else if (key == "Platform") {
        if (val != kPlatformName)
            return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
        l.platform = true;
    } else if (key == "Core") {

        if (val != "Genplus-gx")
            return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
        l.core = true;
    } else if (key == "PAL") {
        const auto b = bk2_boolean(val);
        if (!b)
            return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
        l.pal_key = *b;
        set_region();
    } else if (key == "SyncSettings.o.Region" || key == "SyncSettings.Region") {
        const auto r = gpgx_region(val);
        if (!r)
            return std::unexpected(r.error());
        l.region = *r;
        set_region();
    } else if (key == "SyncSettings.o.ForceVDP" || key == "SyncSettings.ForceVDP") {
        const auto v = val.size() <= kGpgxRegionDigits ? infra::parse_int<std::uint32_t>(val)
                                                       : std::nullopt;
        if (!(v == 0u || infra::ieq(val, "Disabled")))
            return std::unexpected(movie_refusal(CR::Setting, ERR_SITE()));
    } else if (key == "SyncSettings.o.LoadBIOS" || key == "SyncSettings.LoadBIOS") {
        const auto b = bk2_boolean(val);
        if (!b || *b)
            return std::unexpected(movie_refusal(CR::Setting, ERR_SITE()));
    } else if (key == "GmvVersion") {
        const auto v = val.size() <= kDigitsGmvVersion ? infra::parse_int<std::uint32_t>(val)
                                                       : std::nullopt;
        if (!v || *v < '0' || *v > 'Z')
            return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
        f.version = MovieRevision{static_cast<std::uint16_t>(*v)};
        l.gmv = true;
    } else if (key == "GmvPlayers") {
        const std::size_t sp2 = val.find(' ');
        const std::string_view a_field = val.substr(0, sp2);
        const auto a = a_field.size() <= kFlagDigits ? infra::parse_int<std::uint32_t>(a_field)
                                                     : std::nullopt;
        std::optional<std::uint32_t> b;
        if (sp2 != std::string_view::npos) {
            const std::string_view b_field = val.substr(sp2 + 1);
            if (b_field.size() <= kFlagDigits)
                b = infra::parse_int<std::uint32_t>(b_field);
        }
        const auto ok = [](std::optional<std::uint32_t> c) {
            return c == std::uint32_t{'3'} || c == std::uint32_t{'6'};
        };
        if (!ok(a) || !ok(b))
            return std::unexpected(movie_refusal(CR::PortType, ERR_SITE()));
    } else if (key == "GmvFlags") {
        const auto v = val.size() <= kFlagDigits ? infra::parse_int<std::uint32_t>(val)
                                                 : std::nullopt;
        if (!v || *v > kFlagsMax || !l.gmv)
            return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));

        if (f.version >= MovieRevision::of_char('A')) {
            if ((*v & kGmvFlagSavestate) != 0)
                return std::unexpected(movie_refusal(CR::Savestate, ERR_SITE()));
            if ((*v & kGmvFlagMultitap) != 0)
                return std::unexpected(movie_refusal(CR::Multitap, ERR_SITE()));
            f.region = (*v & kGmvFlagPal) != 0 ? MovieRegion::Pal : MovieRegion::Ntsc;
        }
    } else {
        const auto d = bk2_prefixed_digest(key, val, f.digest.has_value());
        if (!d)
            return std::unexpected(d.error());
        if (*d)
            f.digest = **d;
    }
    if (const auto n = rerecord_count(key, val))
        f.rerecords = n;
    f.layout = FormatLayout::of(l.bits());
    return f;
}

Ex<void> MegaDriveBk2Format::finish_header(const MovieFacts& f) const noexcept {
    const Layout l = f.layout.view_as<Layout>();
    if (l.p1 == Pad::None)
        return std::unexpected(movie_refusal(CR::PortType, ERR_SITE()));
    if (l.gmv)
        return {};
    if (f.version != kBizHawkRevision || !l.platform || !l.core)
        return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));

    if (l.region != GpgxRegion::Auto && l.pal_key != (l.region == GpgxRegion::Europe))
        return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
    if (!f.digest)
        return std::unexpected(movie_refusal(CR::Checksum, ERR_SITE()));
    return {};
}

Ex<MovieFrame> MegaDriveBk2Format::frame(
    std::string_view line,
    const MovieFacts& f
) const noexcept {
    constexpr std::size_t kSystemGroupBits = 2;
    constexpr std::size_t kGroupsMax = 3;
    const auto text = bk2_frame_text(line);
    if (!text)
        return std::unexpected(text.error());
    line = *text;
    const Layout l = f.layout.view_as<Layout>();

    std::array<LogGroup, kGroupsMax> groups{};
    std::size_t groups_n = 0;
    const auto add = [&](LogGroup g) {
        groups[groups_n++] = g;
    };
    if (l.sys == Sys::First)
        add(std::nullopt);
    add(l.p1);
    if (l.p2 != Pad::None)
        add(l.p2);
    if (l.sys == Sys::Last)
        add(std::nullopt);
    MovieFrame out{};
    std::string_view rest = line.substr(1);
    std::size_t pad = 0;
    for (std::size_t g = 0; g < groups_n; ++g) {
        const LogGroup group = groups[g];
        const std::size_t columns = group ? columns_of(*group).size() : kSystemGroupBits;
        const std::size_t bar = rest.find('|');
        if (bar != columns)
            return std::unexpected(movie_refusal(CR::BadLine, ERR_SITE()));
        const std::string_view field = rest.substr(0, bar);
        rest.remove_prefix(bar + 1);
        if (!group) {
            const std::string_view names = l.reset_first ? "rP" : "Pr";
            for (std::size_t i = 0; i < kSystemGroupBits; ++i) {
                if (field[i] == '.')
                    continue;
                if (field[i] != names[i])
                    return std::unexpected(movie_refusal(CR::BadLine, ERR_SITE()));

                out.commands = names[i] == 'r' ? out.commands.with_reset()
                                               : out.commands.with_power();
            }
            continue;
        }
        proto::JoyMask m{};
        for (std::size_t i = 0; i < field.size(); ++i) {
            if (field[i] == '.')
                continue;
            if (field[i] != kPadNames[i].mnemonic)
                return std::unexpected(movie_refusal(CR::BadLine, ERR_SITE()));
            m = m.with(kPadNames[i].bit.mask());
        }
        out.mask[pad++] = m;
    }

    if (!rest.empty() && rest != "|")
        return std::unexpected(movie_refusal(CR::BadLine, ERR_SITE()));
    return out;
}

ReplayLead MegaDriveBk2Format::default_lead(const MovieFacts& f) const noexcept {

    return f.layout.view_as<Layout>().gmv ? kGensLead : kGpgxLead;
}

std::optional<IMovieFormat::DigestSpan> MegaDriveBk2Format::rom_digest_span(
    std::span<const std::uint8_t> head,
    proto::FileSize size
) const noexcept {
    constexpr proto::FileSize kMinRomBytes{0x200};
    constexpr std::size_t kSmdMarkerLo = 8;
    constexpr std::size_t kSmdMarkerHi = 9;
    constexpr std::uint8_t kSmdMarkerLoByte = 0xAA;
    constexpr std::uint8_t kSmdMarkerHiByte = 0xBB;

    if (size < kMinRomBytes || !copier_header(size).empty())
        return std::nullopt;
    if (head.size() > kSmdMarkerHi
        && head[kSmdMarkerLo] == kSmdMarkerLoByte
        && head[kSmdMarkerHi] == kSmdMarkerHiByte)
        return std::nullopt;
    return span_past(size, proto::kFileStart);
}

}
