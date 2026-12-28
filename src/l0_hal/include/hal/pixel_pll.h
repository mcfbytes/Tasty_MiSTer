// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "hal/pixel_clock_mhz.h"
#include "hal/pixel_pll_plan.h"
#include "hal/scanrate_clocks.h"

namespace mister::hal {

enum class TrimRoom : std::uint8_t {
    Trims,
    WholeMultiplier,
    Unreached,
};

class IPixelPll {
public:
    virtual ~IPixelPll() = default;

    [[nodiscard]] virtual std::optional<PixelPllPlan> plan(PixelClockMhz target) const noexcept = 0;

    [[nodiscard]] virtual PixelClockMhz held_scanrate_clock(
        const ScanrateClocks& clocks
    ) const noexcept = 0;

    [[nodiscard]] virtual TrimRoom trim_room(PixelClockMhz target) const noexcept = 0;

protected:
    IPixelPll() = default;
    IPixelPll(const IPixelPll&) = default;
    IPixelPll& operator=(const IPixelPll&) = default;
};

}
