// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>

namespace mister::svc::input {

struct BtIdleMinutes {
    std::uint8_t v = 0;
    static const BtIdleMinutes kMax;

    [[nodiscard]] static constexpr BtIdleMinutes clamped(std::int32_t minutes) noexcept;

    [[nodiscard]] constexpr bool never() const noexcept { return v == 0; }

    [[nodiscard]] constexpr std::chrono::minutes span() const noexcept {
        return std::chrono::minutes{v};
    }

    friend constexpr bool operator==(BtIdleMinutes, BtIdleMinutes) = default;
};

inline constexpr BtIdleMinutes BtIdleMinutes::kMax{180};

constexpr BtIdleMinutes BtIdleMinutes::clamped(std::int32_t minutes) noexcept {
    if (minutes <= 0)
        return BtIdleMinutes{};
    if (minutes > kMax.v)
        return kMax;
    return BtIdleMinutes{static_cast<std::uint8_t>(minutes)};
}

}
