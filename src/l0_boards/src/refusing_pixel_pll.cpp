// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/refusing_pixel_pll.h"

namespace mister::boards {

std::optional<hal::PixelPllPlan> RefusingPixelPll::plan(hal::PixelClockMhz) const noexcept {
    TASTY_SEAT_BODY(RefusingPixelPll);
    return std::nullopt;
}

hal::PixelClockMhz RefusingPixelPll::held_scanrate_clock(
    const hal::ScanrateClocks& clocks
) const noexcept {
    TASTY_SEAT_BODY(RefusingPixelPll);
    return clocks.table;
}

hal::TrimRoom RefusingPixelPll::trim_room(hal::PixelClockMhz) const noexcept {
    TASTY_SEAT_BODY(RefusingPixelPll);
    return hal::TrimRoom::Unreached;
}

}
