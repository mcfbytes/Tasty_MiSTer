// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/fractional_pll.h"

#include "svc/video/pll_params.h"
#include "svc/video/pll_solver.h"

namespace mister::svc::video {

std::optional<hal::PixelPllPlan> FractionalPll::plan(hal::PixelClockMhz target) const noexcept {
    TASTY_SEAT_BODY(FractionalPll);
    const auto p = pll::solve(target.mhz());

    if (!p || p->c == 0u)
        return std::nullopt;
    const auto achieved = hal::PixelClockMhz::of(pll::fpix_mhz(target.mhz()));
    if (!achieved)
        return std::nullopt;
    return hal::PixelPllPlan{
        .block = pll::block(*p),
        .achieved = *achieved,
        .approximated = p->approximated
    };
}

hal::PixelClockMhz FractionalPll::held_scanrate_clock(
    const hal::ScanrateClocks& clocks
) const noexcept {
    TASTY_SEAT_BODY(FractionalPll);
    return clocks.exact;
}

}
