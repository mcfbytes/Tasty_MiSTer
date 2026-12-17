// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/pointer_rules.h"

#include <array>
#include <cstdint>

#include "svc/config_snapshot.h"

namespace mister::svc::input {

namespace {

constexpr auto kSpinnerAxes = std::to_array<SpinnerAxis>({SpinnerAxis::X, SpinnerAxis::Y});

}

PointerRules parse_pointer_rules(const ConfigSnapshot& cfg) noexcept {
    const std::uint8_t axis = cfg.spinner_axis_ini();
    return PointerRules{
        .throttle = cfg.mouse_throttle(),
        .sniper = cfg.sniper_mode(),
        .spinner_axis = axis < kSpinnerAxes.size() ? kSpinnerAxes[axis] : SpinnerAxis::Wheel,
        .spinner_throttle = SpinnerThrottle{cfg.spinner_throttle_ini()}
    };
}

}
