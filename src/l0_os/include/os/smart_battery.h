// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <type_traits>

#include "infra/decimal_text.h"
#include "infra/percent.h"
#include "infra/seat.h"
#include "os/types.h"

namespace mister::os {

struct MilliAmps {
    TASTY_SEAT_EXEMPT(component);
    std::uint16_t v = 0;

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr auto operator<=>(MilliAmps, MilliAmps) = default;
};

struct MilliAmpHours {
    TASTY_SEAT_EXEMPT(component);
    std::uint16_t v = 0;

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr auto operator<=>(MilliAmpHours, MilliAmpHours) = default;
};

struct MilliVolts {
    TASTY_SEAT_EXEMPT(component);
    std::uint16_t v = 0;
    static constexpr std::uint16_t kPerVolt = 1000;
    static constexpr std::uint16_t kPerTenth = 100;
    static constexpr std::uint16_t kTenthsPerVolt = kPerVolt / kPerTenth;

    [[nodiscard]] infra::DecimalText volts() const noexcept {
        return infra::DecimalText{v / kPerVolt};
    }

    [[nodiscard]] infra::DecimalText tenth() const noexcept {
        return infra::DecimalText{v / kPerTenth % kTenthsPerVolt};
    }

    friend constexpr auto operator<=>(MilliVolts, MilliVolts) = default;
};

struct SmartBattery {
    TASTY_SEAT_EXEMPT(component);

    struct Flow {
        enum class Way : std::uint8_t { Charging, Discharging };
        Way way = Way::Charging;
        MilliAmps rate{};
        std::optional<std::chrono::minutes> left{};
        friend bool operator==(const Flow&, const Flow&) = default;
    };

    std::optional<infra::Percent> charge{};
    std::optional<MilliAmpHours> held{};
    std::optional<MilliVolts> voltage{};
    std::optional<Flow> flow{};
    friend bool operator==(const SmartBattery&, const SmartBattery&) = default;
};

static_assert(std::is_trivially_copyable_v<SmartBattery>);

struct SmartBatteryMap {
    TASTY_SEAT_EXEMPT(component);
    static constexpr I2cAddr kAddr{0x0B};
    static constexpr I2cReg kVoltage{0x09};
    static constexpr I2cReg kCurrent{0x0A};
    static constexpr I2cReg kCharge{0x0D};
    static constexpr I2cReg kHeld{0x0F};
    static constexpr I2cReg kMinutesToEmpty{0x12};
    static constexpr I2cReg kMinutesToFull{0x13};
};

template <class ReadWord>
[[nodiscard]] SmartBattery read_smart_battery(ReadWord&& read) {
    using Map = SmartBatteryMap;
    constexpr std::uint16_t kMaxPercent = 100;
    constexpr std::int16_t kMaxMilliAmps = 5000;
    constexpr std::int16_t kIdleBelow = -1;
    constexpr std::uint16_t kMaxMinutesToFull = 999;
    constexpr std::uint16_t kMaxMinutesToEmpty = 960;
    constexpr std::uint16_t kMaxHeld = 5000;
    constexpr std::uint16_t kMinMilliVolts = 5000;
    constexpr std::uint16_t kMaxMilliVolts = 20000;

    const auto within =
        [&read](I2cReg reg, std::uint16_t min, std::uint16_t max) -> std::optional<std::uint16_t> {
        return read(reg, [min, max](std::uint16_t word) { return word >= min && word <= max; });
    };

    const auto signed_amps = [](std::uint16_t word) {
        return static_cast<std::int16_t>(word);
    };
    const auto current = [&signed_amps](std::uint16_t word) {
        return signed_amps(word) <= kMaxMilliAmps;
    };
    const auto minutes =
        [&within](I2cReg reg, std::uint16_t max) -> std::optional<std::chrono::minutes> {
        const std::optional<std::uint16_t> left = within(reg, 1, max);
        if (!left)
            return std::nullopt;
        return std::chrono::minutes{*left};
    };

    SmartBattery out{};
    if (const auto pct = within(Map::kCharge, 0, kMaxPercent))
        out.charge = infra::Percent::clamped(*pct);
    if (const std::optional<std::uint16_t> word = read(Map::kCurrent, current)) {
        const std::int16_t amps = signed_amps(*word);
        if (amps > 0) {
            out.flow = SmartBattery::Flow{
                .way = SmartBattery::Flow::Way::Charging,
                .rate = MilliAmps{*word},
                .left = minutes(Map::kMinutesToFull, kMaxMinutesToFull)
            };
        } else if (amps < kIdleBelow) {
            out.flow = SmartBattery::Flow{
                .way = SmartBattery::Flow::Way::Discharging,
                .rate = MilliAmps{static_cast<std::uint16_t>(-amps)},
                .left = minutes(Map::kMinutesToEmpty, kMaxMinutesToEmpty)
            };
        }
    }
    if (const auto held = within(Map::kHeld, 0, kMaxHeld))
        out.held = MilliAmpHours{*held};
    if (const auto volts = within(Map::kVoltage, kMinMilliVolts, kMaxMilliVolts))
        out.voltage = MilliVolts{*volts};
    return out;
}

}
