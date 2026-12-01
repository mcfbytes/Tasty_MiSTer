// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "hal/types.h"

namespace mister::hal {

class RefClockHz {
public:
    static constexpr std::uint64_t kMax = 1'000'000'000u;

    [[nodiscard]] static constexpr std::optional<RefClockHz> of(std::uint64_t hz) noexcept {
        if (hz == 0u || hz > kMax)
            return std::nullopt;
        return RefClockHz{static_cast<std::uint32_t>(hz)};
    }

    [[nodiscard]] constexpr bool accepts(
        TickSpan ticks,
        std::chrono::nanoseconds elapsed,
        Permille tol
    ) const noexcept {
        constexpr std::uint64_t kNsPerSecond = 1'000'000'000u;
        constexpr std::uint64_t kPerMille = 1000u;
        if (elapsed.count() <= 0)
            return false;
        const auto ns = static_cast<std::uint64_t>(elapsed.count());
        const std::uint64_t measured = std::uint64_t{ticks.v} * kNsPerSecond / ns;
        const std::uint64_t slack = std::uint64_t{hz_} * tol.v / kPerMille;
        const std::uint64_t lo = hz_ > slack ? hz_ - slack : 0u;
        return measured >= lo && measured <= std::uint64_t{hz_} + slack;
    }

    [[nodiscard]] constexpr TickSpan ticks_over(std::chrono::microseconds interval) const noexcept {
        constexpr std::uint64_t kUsPerSecond = 1'000'000u;
        return TickSpan{static_cast<std::uint32_t>(
            std::uint64_t{hz_} * static_cast<std::uint64_t>(interval.count()) / kUsPerSecond
        )};
    }

    friend constexpr bool operator==(RefClockHz, RefClockHz) = default;

private:
    constexpr explicit RefClockHz(std::uint32_t hz) noexcept : hz_(hz) {}

    std::uint32_t hz_;
};

}
