// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/prelude.h"
#include "svc/input/device_role.h"
#include "svc/input/key_list.h"
#include "svc/input/quirk_id.h"
#include "svc/input/vid_pid_key.h"
#include "svc/input/wheel_types.h"

namespace mister::svc {
struct ConfigValues;
}

namespace mister::svc::input {

class InputDevice;
struct NodeFacts;

struct DeviceRoleRules {
    KeyList keyboard_joysticks{};
    bool kbd_nomouse = false;
    std::optional<VidPidKey> jamma{};
    std::optional<VidPidKey> jamma2{};
    WheelForce wheel_force = WheelForce::kStockDefault;
    WheelRange wheel_range{};

    [[nodiscard]] bool enumerates_as(const DeviceRoleRules& other) const noexcept;
};

[[nodiscard]] DeviceRoleRules parse_role_rules(const ConfigValues& v) noexcept;

enum class WheelCentring : std::uint8_t { None, Autocentre, Spring };

[[nodiscard]] WheelCentring wheel_centring_of(VidPidKey device) noexcept;

[[nodiscard]] std::optional<QuirkId> classify_role(
    const DeviceRoleRules& rules,
    const NodeFacts& node
) noexcept;

[[nodiscard]] DeviceRole bind_role(
    const DeviceRoleRules& rules,
    VidPidKey device,
    QuirkId quirk
) noexcept;

void apply_wheel_setup(InputDevice& d, const DeviceRoleRules& rules) noexcept;

}
