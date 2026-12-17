// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::svc::input {

class InputDevice;
struct DeviceRoleRules;

void apply_wheel_setup(InputDevice& d, const DeviceRoleRules& rules) noexcept;

}
