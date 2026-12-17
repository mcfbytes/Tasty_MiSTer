// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <chrono>
#include <compare>
#include <cstdint>
#include <limits>
#include <optional>

#include "svc/video/axis_timing.h"
#include "svc/video/fabric_ticks.h"

namespace mister::svc::video {

struct VrrHz {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr std::optional<VrrHz> of(std::uint32_t hz) noexcept {
        if (hz == 0 || hz > std::numeric_limits<std::uint8_t>::max())
            return std::nullopt;
        return VrrHz{static_cast<std::uint8_t>(hz)};
    }

    [[nodiscard]] static constexpr std::optional<VrrHz> of_capped(
        std::uint32_t hz,
        VrrHz ceiling
    ) noexcept {
        return of(hz < std::uint32_t{ceiling.v} ? hz : std::uint32_t{ceiling.v});
    }

    [[nodiscard]] static constexpr std::optional<VrrHz> of_frame(FabricTicks frame) noexcept {
        if (frame == FabricTicks::zero())
            return std::nullopt;
        return of(static_cast<std::uint32_t>(std::chrono::seconds{1} / frame));
    }

    [[nodiscard]] constexpr bool above(std::uint32_t hz) const noexcept {
        return hz < std::uint32_t{v};
    }

    [[nodiscard]] constexpr bool below(std::uint32_t hz) const noexcept {
        return hz > std::uint32_t{v};
    }

    [[nodiscard]] constexpr bool known() const noexcept { return v != 0; }

    [[nodiscard]] constexpr std::uint64_t per_second(std::uint64_t per_frame) const noexcept {
        return per_frame * std::uint64_t{v};
    }

    [[nodiscard]] constexpr std::uint32_t front_porch_slowed_to(
        VrrHz slower,
        const AxisTiming& axis,
        std::uint32_t ceiling
    ) const noexcept {
        const std::uint64_t total = axis.total();
        const std::uint64_t grown = axis.front_porch
            + per_second(total) / std::uint64_t{slower.v}
            - total
            + 1;
        return static_cast<std::uint32_t>(std::min(grown, std::uint64_t{ceiling}));
    }

    [[nodiscard]] constexpr std::uint8_t wire_byte() const noexcept { return v; }

    constexpr void store_byte(std::uint8_t& cell) const noexcept { cell = wire_byte(); }

    friend constexpr auto operator<=>(VrrHz, VrrHz) = default;
};

}
