// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/device_roles.h"

#include <algorithm>
#include <cstdint>
#include <string_view>

#include "svc/config_snapshot.h"
#include "svc/input/admission_rule.h"
#include "svc/input/vid_pid_key.h"
#include "svc/types.h"

namespace mister::svc::input {

namespace {

constexpr Vid kVidLogitech{0x046D};
constexpr Vid kVidFanatec{0x0EB7};
constexpr Vid kVidGuillemot{0x06F8};
constexpr Vid kVidThrustmaster{0x044F};
constexpr Vid kVidArduino{0x2341};
constexpr Vid kVidPidCodes{0x1209};
constexpr Vid kVidReflex{0x16D0};

constexpr VidPidKey kXboxElite2 = VidPidKey::of(Vid{0x045E}, Pid{0x0B00});

struct WheelRow {
    VidPidPattern ids;
    const char* name;
    WheelCentring centring;
};

constexpr WheelRow kWheelRows[] = {
    {{kVidLogitech, Pid{0xC299}}, nullptr, WheelCentring::Autocentre},
    {{kVidLogitech, Pid{0xC29B}}, nullptr, WheelCentring::Autocentre},
    {{kVidLogitech, Pid{0xC24F}}, nullptr, WheelCentring::Autocentre},
    {{kVidLogitech, Pid{0xC294}}, nullptr, WheelCentring::Autocentre},
    {{kVidLogitech, Pid{0xC298}}, nullptr, WheelCentring::Autocentre},
    {{kVidLogitech, Pid{0xC29A}}, nullptr, WheelCentring::Autocentre},
    {{kVidFanatec, Pid{0x0004}}, nullptr, WheelCentring::Spring},
    {{kVidFanatec, Pid{0x0006}}, nullptr, WheelCentring::Spring},
    {{kVidFanatec, Pid{0x0007}}, nullptr, WheelCentring::Spring},
    {{kVidGuillemot, Pid{0x0004}}, nullptr, WheelCentring::Autocentre},
    {{kVidThrustmaster, Pid{0xB655}}, nullptr, WheelCentring::None},
    {{kVidThrustmaster, Pid{0xB65B}}, nullptr, WheelCentring::None},
    {{kVidThrustmaster, Pid{0xB66E}}, nullptr, WheelCentring::None},
    {{.vid = kVidArduino}, "RZordPsWheel", WheelCentring::None},
    {{kVidPidCodes, Pid{0x595A}}, "RZordPsWheel", WheelCentring::None},
    {{kVidReflex, Pid{0x127E}}, "ReflexPSWheel", WheelCentring::None},
};

[[nodiscard]] bool is_wheel(const NodeFacts& node) noexcept {
    const VidPidKey key = VidPidKey::of(node.vid, node.pid);
    return std::ranges::any_of(kWheelRows, [&](const WheelRow& r) {
        if (!r.ids.matches(key))
            return false;
        return r.name == nullptr || node.name.find(r.name) != std::string_view::npos;
    });
}

[[nodiscard]] std::optional<VidPidKey> interface_key(Vid vid, Pid pid) noexcept {
    if (vid == kAnyVid || pid == kAnyPid)
        return std::nullopt;
    return VidPidKey::of(vid, pid);
}

}

bool DeviceRoleRules::enumerates_as(const DeviceRoleRules& other) const noexcept {
    return std::ranges::equal(keyboard_joysticks.listed(), other.keyboard_joysticks.listed())
        && jamma == other.jamma
        && jamma2 == other.jamma2
        && wheel_force == other.wheel_force
        && wheel_range == other.wheel_range;
}

DeviceRoleRules parse_role_rules(const ConfigSnapshot& cfg) noexcept {
    DeviceRoleRules out{};
    out.keyboard_joysticks = KeyList::of_cfg(cfg.keyboard_as_joystick_ini());
    out.kbd_nomouse = cfg.kbd_nomouse();
    out.jamma = interface_key(cfg.jamma_vid(), cfg.jamma_pid());
    out.jamma2 = interface_key(cfg.jamma2_vid(), cfg.jamma2_pid());
    out.wheel_force = WheelForce::clamped(cfg.wheel_force_ini());
    out.wheel_range = WheelRange::clamped(cfg.wheel_range_ini());
    return out;
}

WheelCentring wheel_centring_of(VidPidKey device) noexcept {
    for (const WheelRow& r : kWheelRows)
        if (r.ids.matches(device))
            return r.centring;
    return WheelCentring::None;
}

std::optional<QuirkId> classify_role(const DeviceRoleRules& rules, const NodeFacts& node) noexcept {
    const VidPidKey key = VidPidKey::of(node.vid, node.pid);
    if (is_wheel(node))
        return QuirkId::Wheel;
    if (key == kXboxElite2)
        return QuirkId::Shift;
    if (rules.jamma2 == key)
        return QuirkId::Jamma2;
    if (rules.jamma == key)
        return QuirkId::Jamma;
    return std::nullopt;
}

DeviceRole bind_role(const DeviceRoleRules& rules, VidPidKey device, QuirkId quirk) noexcept {
    if (quirk == QuirkId::Jamma)
        return DeviceRole{RoleKind::Jamma};
    if (quirk == QuirkId::Jamma2)
        return DeviceRole{RoleKind::Jamma2};
    if (quirk == QuirkId::Wheel)
        return DeviceRole{RoleKind::Wheel};
    if (rules.keyboard_joysticks.lists(device))
        return DeviceRole{RoleKind::KeyboardJoystick};
    return DeviceRole{};
}

}
