// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>

#include "svc/input/abs_value.h"
#include "svc/input/axis_cal.h"

namespace mister::svc::input {

struct GunRange {
    AbsValue lo{};
    AbsValue hi{};

    [[nodiscard]] static constexpr GunRange of(AbsValue r) noexcept { return GunRange{r, r}; }

    [[nodiscard]] constexpr GunRange widened(AbsValue r) const noexcept {
        return GunRange{std::min(lo, r), std::max(hi, r)};
    }

    [[nodiscard]] constexpr bool spans() const noexcept { return lo != hi; }

    [[nodiscard]] constexpr AxisCal over(AxisCal device) const noexcept {
        device.min = lo;
        device.max = hi;
        return device;
    }

    friend constexpr bool operator==(GunRange, GunRange) = default;
};

}
