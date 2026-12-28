// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "svc/input/wheel_types.h"

namespace mister::svc::input {

enum class RoleKind : std::uint8_t { None, KeyboardJoystick, Jamma, Jamma2, Wheel };

struct DeviceRole {
    RoleKind kind = RoleKind::None;
    WheelAxes wheel{};

    [[nodiscard]] constexpr bool is_keyboard_joystick() const noexcept {
        return kind == RoleKind::KeyboardJoystick;
    }

    friend constexpr bool operator==(DeviceRole, DeviceRole) = default;
};

}
