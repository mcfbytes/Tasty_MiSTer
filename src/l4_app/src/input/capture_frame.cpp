// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/axis_level.h"

#include <algorithm>

#include "svc/input/analog_xy.h"

namespace mister::app::input {

AxisLevel AxisLevel::of(svc::input::AbsValue raw, const svc::input::AxisCal& cal) noexcept {
    if (!cal.spans())
        return AxisLevel{};
    const std::int64_t span = std::int64_t{cal.max.v} - cal.min.v;
    const std::int64_t off = (std::int64_t{raw.v} - cal.min.v) + (std::int64_t{raw.v} - cal.max.v);
    const std::int64_t level = std::clamp<std::int64_t>(off * kFull.v / span, -kFull.v, kFull.v);
    return AxisLevel{static_cast<std::int16_t>(level)};
}

AxisLevel AxisLevel::of(svc::input::AbsValue aim, svc::input::GunRange seen) noexcept {
    return of(aim, seen.over(svc::input::AxisCal{}));
}

AxisLevel AxisLevel::of_deadzone(svc::Deadzone zone) noexcept {
    std::int32_t swallowed = 0;
    while (swallowed < svc::Deadzone::kMax && zone.swallows(swallowed + 1))
        ++swallowed;
    return AxisLevel{
        static_cast<std::int16_t>(swallowed * kFull.v / svc::input::AnalogXy::kAxisMax)
    };
}

}
