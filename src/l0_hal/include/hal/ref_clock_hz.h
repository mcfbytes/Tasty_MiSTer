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
        if (elapsed.count() <= 0)
            return false;
        return ticks.rate_over(elapsed).within(tol, TickRate{hz_});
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
