// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/tas/megadrive_movie_codec.h"

#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace mister::cores::tas {
namespace {

using Layout = MegaDriveMovieCodec::Layout;
using GpgxRegion = MegaDriveMovieCodec::Layout::GpgxRegion;
using CoreRegion = MegaDriveMovieCodec::Layout::CoreRegion;

struct SettingRule {
    proto::BitField field;
    std::uint8_t allowed;
    std::string_view name;
};

constexpr std::array<SettingRule, 8> kRules{{
    {{proto::StatusBit{4}, 1}, 0x01, "Swap Joysticks"},
    {{proto::StatusBit{37}, 3}, 0x01, "Multitap"},
    {{proto::StatusBit{18}, 2}, 0x01, "Mouse"},
    {{proto::StatusBit{21}, 2}, 0x01, "Keyboard"},
    {{proto::StatusBit{40}, 2}, 0x01, "Gun Control"},
    {{proto::StatusBit{62}, 2}, 0x01, "SNAC"},
    {{proto::StatusBit{61}, 1}, 0x01, "Pause When OSD is Open"},
    {{proto::StatusBit{12}, 1}, 0x01, "TMSS"},
}};
constexpr proto::BitField kSixButtonField{proto::StatusBit{5}, 1};

constexpr proto::BitField kRegionField{proto::StatusBit{6}, 2};

constexpr proto::BitField kAutoRegionField{proto::StatusBit{8}, 2};

constexpr proto::BitField kPriorityField{proto::StatusBit{27}, 2};
constexpr unsigned kAutoDisabled = 2;
constexpr unsigned kUsJpEu = 2;

constexpr ClockHz kClkMdNtscHz{107'386'350};
constexpr ClockHz kClkMdPalHz{106'406'848};

constexpr std::uint64_t kLineClk = 6840;

constexpr std::uint64_t kHoldClk = 5 * 32768 / 2;

constexpr LateFrames kLateFrames{2};

}

Layout Layout::of(std::uint16_t b) noexcept {
    constexpr unsigned kPadMask = 0x3;
    constexpr unsigned kP2Shift = 2;
    constexpr unsigned kSysShift = 4;
    constexpr unsigned kResetFirstShift = 6;
    constexpr unsigned kGmvShift = 7;
    constexpr unsigned kRegionShift = 8;
    constexpr unsigned kRegionMask = 0x3;
    constexpr unsigned kPalKeyShift = 10;
    constexpr unsigned kPlatformShift = 11;
    constexpr unsigned kCoreShift = 12;

    constexpr std::size_t kRegionCodes = kRegionMask + 1;
    static constexpr std::array<GpgxRegion, kRegionCodes>
        kRegionByCode{GpgxRegion::Auto, GpgxRegion::Usa, GpgxRegion::Europe, GpgxRegion::JapanNtsc};
    Layout l{};
    l.p1 = static_cast<Pad>(b & kPadMask);
    l.p2 = static_cast<Pad>((b >> kP2Shift) & kPadMask);
    l.sys = static_cast<Sys>((b >> kSysShift) & kPadMask);
    l.reset_first = ((b >> kResetFirstShift) & 1u) != 0;
    l.gmv = ((b >> kGmvShift) & 1u) != 0;
    l.region = kRegionByCode[(b >> kRegionShift) & kRegionMask];
    l.pal_key = ((b >> kPalKeyShift) & 1u) != 0;
    l.platform = ((b >> kPlatformShift) & 1u) != 0;
    l.core = ((b >> kCoreShift) & 1u) != 0;
    return l;
}

std::uint16_t Layout::bits() const noexcept {
    constexpr unsigned kP2Shift = 2;
    constexpr unsigned kSysShift = 4;
    constexpr unsigned kResetFirstShift = 6;
    constexpr unsigned kGmvShift = 7;
    constexpr unsigned kRegionShift = 8;
    constexpr unsigned kPalKeyShift = 10;
    constexpr unsigned kPlatformShift = 11;
    constexpr unsigned kCoreShift = 12;
    return static_cast<std::uint16_t>(
        static_cast<unsigned>(p1)
        | static_cast<unsigned>(p2) << kP2Shift
        | static_cast<unsigned>(sys) << kSysShift
        | unsigned{reset_first} << kResetFirstShift
        | unsigned{gmv} << kGmvShift
        | unsigned{std::to_underlying(region)} << kRegionShift
        | unsigned{pal_key} << kPalKeyShift
        | unsigned{platform} << kPlatformShift
        | unsigned{core} << kCoreShift
    );
}

std::optional<CoreRegion> Layout::core_region() const noexcept {
    switch (region) {
        case GpgxRegion::Usa:
            return CoreRegion::Usa;
        case GpgxRegion::Europe:
            return CoreRegion::Europe;
        case GpgxRegion::JapanNtsc:
            return CoreRegion::Japan;
        case GpgxRegion::Auto:
            break;
    }
    return std::nullopt;
}

IReplayCore::SettingNeeds MegaDriveMovieCodec::setting_needs(const MovieFacts& f) const noexcept {
    constexpr std::uint8_t kRegionAuto = 0;
    constexpr std::uint8_t kRegionEu = 2;
    const auto one = [](std::uint8_t v) {
        return static_cast<std::uint16_t>(1u << v);
    };
    SettingNeeds out{};
    for (const SettingRule& r : kRules) {
        out.add(
            {.field = r.field,
             .allowed = proto::ValueSet{r.allowed},
             .preferred = proto::FieldValue{static_cast<std::uint32_t>(
                 std::countr_zero(r.allowed)
             )},
             .name = r.name}
        );
    }
    const Layout l = f.layout.view_as<Layout>();
    const std::uint8_t six = l.p1 == Pad::Six || l.p2 == Pad::Six ? 1u : 0u;
    out.add(
        {.field = kSixButtonField,
         .allowed = proto::ValueSet{one(six)},
         .preferred = proto::FieldValue{six},
         .name = "6 Buttons Mode"}
    );

    if ((!l.gmv && l.region == GpgxRegion::Auto) || (l.gmv && f.region != MovieRegion::Pal)) {

        out.add(
            {.field = kAutoRegionField,
             .allowed = proto::ValueSet{one(kRegionAuto)},
             .preferred = proto::FieldValue{kRegionAuto},
             .name = "Auto Region"}
        );
        out.add(
            {.field = kPriorityField,
             .allowed = proto::ValueSet{one(kUsJpEu)},
             .preferred = proto::FieldValue{kUsJpEu},
             .name = "Priority"}
        );
        return out;
    }
    out.add(
        {.field = kAutoRegionField,
         .allowed = proto::ValueSet{one(kAutoDisabled)},
         .preferred = proto::FieldValue{kAutoDisabled},
         .name = "Auto Region"}
    );
    if (l.gmv) {
        out.add(
            {.field = kRegionField,
             .allowed = proto::ValueSet{one(kRegionEu)},
             .preferred = proto::FieldValue{kRegionEu},
             .name = "Region"}
        );
        return out;
    }

    const std::optional<CoreRegion> core = l.core_region();
    if (!core) {
        out.add(
            {.field = kRegionField,
             .allowed = proto::ValueSet{},
             .preferred = proto::FieldValue{},
             .name = "Region"}
        );
        return out;
    }
    const proto::FieldValue want{std::to_underlying(*core)};
    out.add({.field = kRegionField, .allowed = want.bit(), .preferred = want, .name = "Region"});
    return out;
}

IReplayCore::Raster MegaDriveMovieCodec::raster(const MovieFacts& f) const noexcept {
    constexpr std::uint32_t kPalFramePeriodNs = 20'120'134;
    constexpr std::uint32_t kPalLine0Ns = 3'535'487;
    constexpr std::uint32_t kNtscFramePeriodNs = 16'688'154;
    constexpr std::uint32_t kNtscLine0Ns = 1'783'467;

    if (f.region == MovieRegion::Pal)
        return {
            .period_ns = std::chrono::nanoseconds{kPalFramePeriodNs},
            .line0_ns = std::chrono::nanoseconds{kPalLine0Ns}
        };
    return {
        .period_ns = std::chrono::nanoseconds{kNtscFramePeriodNs},
        .line0_ns = std::chrono::nanoseconds{kNtscLine0Ns}
    };
}

IReplayCore::PowerOn MegaDriveMovieCodec::power_on(const MovieFacts& f) const noexcept {
    constexpr std::uint64_t kHalf = 2;
    constexpr std::uint64_t kPalHalfLines = 626;
    constexpr std::uint64_t kNtscHalfLines = 524;
    constexpr std::uint64_t kPowerOnLineTriple = 3;
    constexpr std::uint64_t kActiveLines = 224;
    const bool pal = f.region == MovieRegion::Pal;
    const std::uint64_t lines2 = pal ? kPalHalfLines : kNtscHalfLines;

    const std::uint64_t phase2 = f.layout.view_as<Layout>().gmv
        ? lines2 / kHalf
        : kPowerOnLineTriple * lines2 / kHalf - kHalf * kActiveLines;
    return {
        .clocks = CoreClocks{kHoldClk + phase2 * kLineClk / kHalf},
        .clock_hz = pal ? kClkMdPalHz : kClkMdNtscHz,
        .late_frames = kLateFrames
    };
}

}
