// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::svc::input {

enum class RoleKind : std::uint8_t { None, KeyboardJoystick, Jamma, Jamma2, Wheel };

struct DeviceRole {
    RoleKind kind = RoleKind::None;
    friend constexpr bool operator==(DeviceRole, DeviceRole) = default;
};

}
