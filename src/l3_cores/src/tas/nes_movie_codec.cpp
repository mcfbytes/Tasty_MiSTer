// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/tas/nes_movie_codec.h"

#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>

namespace mister::cores::tas {
namespace {

struct SettingRule {
    proto::BitField field;
    std::uint8_t allowed;
    std::string_view name;
};

constexpr proto::BitField kRamClearField{proto::StatusBit{65}, 2};
constexpr std::uint8_t kRamClearZero = 1;
constexpr std::uint8_t kRamClearFf = 2;
constexpr std::uint8_t kRamClearRandom = 3;

constexpr std::uint8_t ram_clear_value(IReplayCore::RamFill fill) noexcept {
    switch (fill) {
        case IReplayCore::RamFill::Zero:
            return kRamClearZero;
        case IReplayCore::RamFill::Ff:
            return kRamClearFf;
        case IReplayCore::RamFill::Random:
            return kRamClearRandom;
    }
    __builtin_unreachable();
}

constexpr std::array<SettingRule, 7> kRules{{
    {{proto::StatusBit{9}, 1}, 0x01, "Swap Joysticks"},
    {{proto::StatusBit{51}, 2}, 0x01, "SNAC"},
    {{proto::StatusBit{10}, 1}, 0x01, "Multitap"},
    {{proto::StatusBit{32}, 3}, 0x01, "Peripheral"},
    {{proto::StatusBit{53}, 1}, 0x01, "Famicom Keyboard"},
    {{proto::StatusBit{41}, 1}, 0x01, "Pause when OSD is open"},
    {kRamClearField, 0x06, "RAM Clear"},
}};

constexpr proto::BitField kSysTypeField{proto::StatusBit{23}, 2};

constexpr CoreClocks kRamClearClocks{0xF'FFFFull * 16u + 259u};

constexpr ClockHz kClkNtscHz{21'477'272};
constexpr ClockHz kClkPalHz{21'281'370};

}

IReplayCore::SettingNeeds NesMovieCodec::setting_needs(const MovieFacts& f) const noexcept {
    constexpr std::uint8_t kSysNtsc = 1;
    constexpr std::uint8_t kSysPal = 2;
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

    const std::uint8_t want = f.region == MovieRegion::Pal ? kSysPal : kSysNtsc;
    out.add(
        {.field = kSysTypeField,
         .allowed = proto::ValueSet{static_cast<std::uint16_t>(1u << want)},
         .preferred = proto::FieldValue{want},
         .name = "System Type"}
    );
    return out;
}

std::optional<IReplayCore::SettingNeed> NesMovieCodec::ram_fill_need(RamFill fill) const noexcept {

    const std::uint8_t v = ram_clear_value(fill);
    return SettingNeed{
        .field = kRamClearField,
        .allowed = proto::ValueSet{static_cast<std::uint16_t>(1u << v)},
        .preferred = proto::FieldValue{v},
        .name = "RAM Clear"
    };
}

IReplayCore::Raster NesMovieCodec::raster(const MovieFacts& f) const noexcept {
    constexpr std::uint32_t kPalFramePeriodNs = 19'997'209;
    constexpr std::uint32_t kPalLine0Ns = 2'755'893;
    constexpr std::uint32_t kNtscFramePeriodNs = 16'639'265;
    constexpr std::uint32_t kNtscLine0Ns = 1'143'173;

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

IReplayCore::PowerOn NesMovieCodec::power_on(const MovieFacts& f) const noexcept {
    constexpr std::uint8_t kRamClearWhen = 0x0E;

    return {
        .clocks = kRamClearClocks,
        .clock_hz = f.region == MovieRegion::Pal ? kClkPalHz : kClkNtscHz,
        .field = kRamClearField,
        .when = proto::ValueSet{kRamClearWhen}
    };
}

}
