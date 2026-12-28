// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/decimal_text.h"
#include "infra/percent.h"
#include "os/ff_level.h"
#include "os/ff_strength.h"
#include "svc/types.h"

namespace mister::svc::input {

struct WheelForce {
    infra::Percent v{};
    static const WheelForce kMax;
    static const WheelForce kStockDefault;

    [[nodiscard]] static constexpr WheelForce clamped(std::uint8_t key) noexcept;

    [[nodiscard]] constexpr os::FfLevel ff_level() const noexcept { return os::FfLevel::of(v); }

    [[nodiscard]] constexpr os::FfStrength share_of(os::FfStrength asked) const noexcept {
        return asked.scaled(v);
    }

    friend constexpr bool operator==(WheelForce, WheelForce) = default;
};

inline constexpr WheelForce WheelForce::kMax{infra::Percent::kFull};
inline constexpr WheelForce WheelForce::kStockDefault{*infra::Percent::of(50)};

constexpr WheelForce WheelForce::clamped(std::uint8_t key) noexcept {
    return WheelForce{infra::Percent::of(key).value_or(infra::Percent::kFull)};
}

struct WheelRange {
    std::uint16_t v = 0;
    static const WheelRange kMax;
    [[nodiscard]] static constexpr WheelRange clamped(std::uint16_t key) noexcept;

    [[nodiscard]] constexpr bool set() const noexcept { return v != 0; }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(WheelRange, WheelRange) = default;
};

inline constexpr WheelRange WheelRange::kMax{1000};

constexpr WheelRange WheelRange::clamped(std::uint16_t key) noexcept {
    return key > kMax.v ? kMax : WheelRange{key};
}

enum class PedalRest : std::uint8_t { AtMax, AtMin };

struct WheelAxes {
    EvdevCode steer{};
    std::optional<EvdevCode> accel{};
    std::optional<EvdevCode> brake{};
    std::optional<EvdevCode> clutch{};
    std::optional<EvdevCode> combo{};
    PedalRest rest = PedalRest::AtMax;
    friend constexpr bool operator==(const WheelAxes&, const WheelAxes&) = default;
};

}
