// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/pointer_rules.h"

#include <array>

#include "svc/config_snapshot.h"

namespace mister::svc::input {

namespace {

constexpr auto kSpinnerAxes = std::to_array<SpinnerAxis>({SpinnerAxis::X, SpinnerAxis::Y});

}

PointerRules parse_pointer_rules(const ConfigValues& v) noexcept {
    return PointerRules{
        .throttle = MouseThrottle::of(v.mouse_throttle),
        .sniper = v.sniper_mode != 0,
        .spinner_axis = v.spinner_axis < kSpinnerAxes.size() ? kSpinnerAxes[v.spinner_axis]
                                                             : SpinnerAxis::Wheel,
        .spinner_throttle = SpinnerThrottle{v.spinner_throttle}
    };
}

}
