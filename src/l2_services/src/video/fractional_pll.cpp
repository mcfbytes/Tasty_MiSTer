// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/fractional_pll.h"

#include <cmath>
#include <cstdint>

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

hal::TrimRoom FractionalPll::trim_room(hal::PixelClockMhz target) const noexcept {
    TASTY_SEAT_BODY(FractionalPll);

    constexpr double kWholeGuard = 10.0 / 1'000'000.0;
    const auto found = pll::find(target.mhz());
    if (found && found->k != kPllZeroFraction) {
        return target.mhz() * found->c <= kFvcoMaxMhz ? hal::TrimRoom::Trims
                                                      : hal::TrimRoom::Unreached;
    }

    const std::uint32_t c = found ? found->c : pll::approximate(target.mhz()).c;
    if (c == 0u)
        return hal::TrimRoom::Unreached;
    const double multiplier = target.mhz() * c / kFvcoStepMhz;
    return std::abs(multiplier - std::round(multiplier)) < multiplier * kWholeGuard
        ? hal::TrimRoom::WholeMultiplier
        : hal::TrimRoom::Unreached;
}

}
