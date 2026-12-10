// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "svc/input/abs_value.h"

namespace mister::svc::input {

struct AxisCal {
    AbsValue min{};
    AbsValue max{};
    AbsValue flat{};
    AbsValue fuzz{};
    std::int32_t seen_max = 0;

    [[nodiscard]] constexpr bool spans() const noexcept { return max > min; }

    [[nodiscard]] constexpr bool hat() const noexcept {
        return (min == kSignedHatLow && max == kSignedHatHigh)
            || (min == AbsValue{} && max == kUnsignedHatHigh);
    }

private:
    static constexpr AbsValue kSignedHatLow{-1};
    static constexpr AbsValue kSignedHatHigh{1};
    static constexpr AbsValue kUnsignedHatHigh{2};
};

constexpr bool AbsValue::below_centre_of(const AxisCal& cal) const noexcept {
    constexpr std::int32_t kHalves = 2;
    constexpr std::int32_t kQuarters = 4;
    const std::int32_t range = cal.max.v - cal.min.v + 1;
    return v < cal.min.v + range / kHalves - range / kQuarters;
}

constexpr bool AbsValue::above_centre_of(const AxisCal& cal) const noexcept {
    constexpr std::int32_t kHalves = 2;
    constexpr std::int32_t kQuarters = 4;
    const std::int32_t range = cal.max.v - cal.min.v + 1;
    return v > cal.min.v + range / kHalves + range / kQuarters;
}

constexpr std::int32_t AbsValue::recentred_in(
    const AxisCal& cal,
    std::int32_t reach
) const noexcept {
    constexpr std::int32_t kHalves = 2;
    const std::int32_t half = (cal.max.v - cal.min.v) / kHalves;
    if (half == 0)
        return 0;
    std::int32_t at = v;
    if (at < cal.min.v)
        at = cal.min.v;
    else if (at > cal.max.v)
        at = cal.max.v;
    return (at - (cal.min.v + cal.max.v) / kHalves) * reach / half;
}

}
