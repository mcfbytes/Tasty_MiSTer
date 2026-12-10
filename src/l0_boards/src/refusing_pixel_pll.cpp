// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/refusing_pixel_pll.h"

namespace mister::boards {

std::optional<hal::PixelPllPlan> RefusingPixelPll::plan(hal::PixelClockMhz) const noexcept {
    TASTY_SEAT_BODY(RefusingPixelPll);
    return std::nullopt;
}

}
