// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/pixel_clock_mhz.h"
#include "hal/pixel_pll.h"
#include "hal/pixel_pll_plan.h"
#include "infra/seat.h"

namespace mister::boards::agilex5 {

class IntegerPll final : public hal::IPixelPll {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] std::optional<hal::PixelPllPlan> plan(
        hal::PixelClockMhz target
    ) const noexcept override;

    [[nodiscard]] hal::PixelClockMhz held_scanrate_clock(
        const hal::ScanrateClocks& clocks
    ) const noexcept override;

    [[nodiscard]] hal::TrimRoom trim_room(hal::PixelClockMhz target) const noexcept override;
};

}
