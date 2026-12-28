// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/tas/psx_movie_codec.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "cores/manifests/psx.h"
#include "hal/reg_field.h"
#include "infra/path_parts.h"

namespace mister::cores::tas {

namespace {

using MovieEmu = PsxMovieCodec::Emu;
using Layout = PsxMovieCodec::Layout;

struct SettingRule {
    proto::BitField field;
    std::uint8_t want;
    std::string_view name;
};

constexpr std::array<SettingRule, 22> kRules{{
    {{proto::StatusBit{45}, 4}, 2, "Pad1"},
    {{proto::StatusBit{49}, 4}, 1, "Pad2"},
    {{proto::StatusBit{56}, 2}, 0, "Multitap"},
    {{proto::StatusBit{16}, 1}, 0, "Fastboot"},
    {{proto::StatusBit{42}, 1}, 0, "CD Lid"},
    {{proto::StatusBit{64}, 1}, 1, "Pause when OSD open"},
    {{proto::StatusBit{72}, 1}, 0, "Pause when CD slow"},
    {{proto::StatusBit{21}, 1}, 0, "CD Fast Seek"},
    {{proto::StatusBit{75}, 3}, 0, "CD Speed"},
    {{proto::StatusBit{78}, 1}, 0, "Limit Max CD Speed"},
    {{proto::StatusBit{79}, 2}, 0, "Turbo"},
    {{proto::StatusBit{15}, 1}, 0, "PAL 60Hz Hack"},
    {{proto::StatusBit{85}, 1}, 0, "RAM(Homebrew)"},
    {{proto::StatusBit{90}, 1}, 0, "GPU Slowdown"},
    {{proto::StatusBit{89}, 1}, 0, "480i to 480p Hack"},
    {{proto::StatusBit{53}, 2}, 0, "Widescreen Hack"},
    {{proto::StatusBit{88}, 1}, 0, "Fast CD DMA Timing"},
    {{proto::StatusBit{92}, 1}, 0, "Old GPU(CXD8514Q)"},
    {{proto::StatusBit{43}, 1}, 0, "RepTimingSPUDMA"},
    {{proto::StatusBit{44}, 1}, 0, "SPU RAM select"},
    {{proto::StatusBit{63}, 1}, 1, "Automount Memory Card 1"},
    {{proto::StatusBit{71}, 1}, 1, "Save to SDCard"},
}};

constexpr proto::BitField kSystemTypeField{proto::StatusBit{39}, 2};
constexpr WideIoIndex kBiosDest{0xC0};

}

namespace {

enum class LayoutField : std::uint8_t { Emu, Region, Platform, LogKey, PadDigital, CardOff };
using LayoutBits = hal::RegField<std::uint16_t>;
constexpr LayoutBits kEmuBits{0, 0x3};
constexpr LayoutBits kRegionBits{2, 0x3};
constexpr LayoutBits kPlatformBits{4, 0x1};
constexpr LayoutBits kLogKeyBits{5, 0x1};
constexpr LayoutBits kPadDigitalBits{6, 0x1};
constexpr LayoutBits kCardOffBits{7, 0x1};
static_assert(
    [] {
        std::uint16_t seen = 0;
        for (const LayoutBits& row :
             {kEmuBits, kRegionBits, kPlatformBits, kLogKeyBits, kPadDigitalBits, kCardOffBits}) {
            if ((seen & row.word_mask()) != 0)
                return false;
            seen = static_cast<std::uint16_t>(seen | row.word_mask());
        }
        return seen == 0xFF;
    }(),
    "the six layout fields tile the low byte without overlap"
);

constexpr const LayoutBits& bits_of(LayoutField f) noexcept {
    switch (f) {
        case LayoutField::Emu:
            return kEmuBits;
        case LayoutField::Region:
            return kRegionBits;
        case LayoutField::Platform:
            return kPlatformBits;
        case LayoutField::LogKey:
            return kLogKeyBits;
        case LayoutField::PadDigital:
            return kPadDigitalBits;
        case LayoutField::CardOff:
            return kCardOffBits;
    }
    return kEmuBits;
}

constexpr unsigned field_of(std::uint16_t bits, LayoutField f) noexcept {
    return bits_of(f).get(bits);
}

constexpr unsigned pack_field(LayoutField f, unsigned value) noexcept {
    const LayoutBits& row = bits_of(f);
    return (value & row.mask) << row.lsb;
}

}

Layout Layout::of(std::uint16_t b) noexcept {
    Layout l{};
    l.emu = static_cast<MovieEmu>(field_of(b, LayoutField::Emu));
    l.firmware_region = kRegionByCode[field_of(b, LayoutField::Region)];
    l.platform = field_of(b, LayoutField::Platform) != 0;
    l.log_key = field_of(b, LayoutField::LogKey) != 0;
    l.pad_digital = field_of(b, LayoutField::PadDigital) != 0;
    l.card_off = field_of(b, LayoutField::CardOff) != 0;
    return l;
}

std::uint16_t Layout::bits() const noexcept {
    return static_cast<std::uint16_t>(
        pack_field(LayoutField::Emu, static_cast<unsigned>(emu))
        | pack_field(LayoutField::Region, std::to_underlying(firmware_region))
        | pack_field(LayoutField::Platform, unsigned{platform})
        | pack_field(LayoutField::LogKey, unsigned{log_key})
        | pack_field(LayoutField::PadDigital, unsigned{pad_digital})
        | pack_field(LayoutField::CardOff, unsigned{card_off})
    );
}

IReplayCore::SettingNeeds PsxMovieCodec::setting_needs(const MovieFacts& f) const noexcept {
    SettingNeeds out{};
    for (const SettingRule& r : kRules) {
        out.add(
            {.field = r.field,
             .allowed = proto::ValueSet{static_cast<std::uint16_t>(1u << r.want)},
             .preferred = proto::FieldValue{r.want},
             .name = r.name}
        );
    }

    const auto region = std::to_underlying(f.layout.view_as<Layout>().firmware_region);
    out.add(
        {.field = kSystemTypeField,
         .allowed = proto::ValueSet{static_cast<std::uint16_t>(1u << region)},
         .preferred = proto::FieldValue{region},
         .name = "System Type"}
    );
    return out;
}

IReplayCore::Raster PsxMovieCodec::raster(const MovieFacts& f) const noexcept {

    if (f.region == MovieRegion::Pal)
        return {
            .period_ns = std::chrono::nanoseconds{20'101'789},
            .line0_ns = std::chrono::nanoseconds{4'609'327}
        };
    return {
        .period_ns = std::chrono::nanoseconds{16'717'562},
        .line0_ns = std::chrono::nanoseconds{1'334'862}
    };
}

IReplayCore::PowerOn PsxMovieCodec::power_on(const MovieFacts&) const noexcept {
    return {.p0 = Parity::AfterSilence, .event = PowerOnEvent::ResetPulse};
}

std::optional<IReplayCore::Companion> PsxMovieCodec::companion(
    std::string_view rom,
    const MovieFacts& f
) const {
    if (!f.firmware)
        return std::nullopt;

    const std::string_view dir = infra::dir_prefix(rom);
    const std::string_view up = dir.empty() ? dir : dir.substr(0, dir.size() - 1);
    Companion c{};
    std::size_t n = 0;
    for (const BootAsset& row : manifests::kPsxBootAssets) {
        if (n == c.paths.size() || row.dest != kBiosDest)
            continue;
        c.size = row.exact_size.value_or(proto::FileSize{});
        if (row.anchor == AssetAnchor::ImageDir && !dir.empty()) {
            c.paths[n++] = std::string(dir) + std::string(row.name);
        } else if (
            row.anchor == AssetAnchor::ImageParentDir && up.find('/') != std::string_view::npos
        ) {
            c.paths[n++] = std::string(infra::dir_prefix(up)) + std::string(row.name);
        }
    }
    if (n == 0)
        return std::nullopt;
    return c;
}

}
