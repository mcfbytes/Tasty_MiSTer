// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/device_roles.h"

#include <linux/input.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string_view>

#include "infra/path_text.h"
#include "os/ff_effect_id.h"
#include "os/small_file.h"
#include "svc/config_snapshot.h"
#include "svc/input/admission_rule.h"
#include "svc/input/input_device.h"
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
    Vid vid;
    Pid pid;
    const char* name;
    WheelCentring centring;
};

constexpr WheelRow kWheelRows[] = {
    {kVidLogitech, Pid{0xC299}, nullptr, WheelCentring::Autocentre},
    {kVidLogitech, Pid{0xC29B}, nullptr, WheelCentring::Autocentre},
    {kVidLogitech, Pid{0xC24F}, nullptr, WheelCentring::Autocentre},
    {kVidLogitech, Pid{0xC294}, nullptr, WheelCentring::Autocentre},
    {kVidLogitech, Pid{0xC298}, nullptr, WheelCentring::Autocentre},
    {kVidLogitech, Pid{0xC29A}, nullptr, WheelCentring::Autocentre},
    {kVidFanatec, Pid{0x0004}, nullptr, WheelCentring::Spring},
    {kVidFanatec, Pid{0x0006}, nullptr, WheelCentring::Spring},
    {kVidFanatec, Pid{0x0007}, nullptr, WheelCentring::Spring},
    {kVidGuillemot, Pid{0x0004}, nullptr, WheelCentring::Autocentre},
    {kVidThrustmaster, Pid{0xB655}, nullptr, WheelCentring::None},
    {kVidThrustmaster, Pid{0xB65B}, nullptr, WheelCentring::None},
    {kVidThrustmaster, Pid{0xB66E}, nullptr, WheelCentring::None},
    {kVidArduino, kAnyPid, "RZordPsWheel", WheelCentring::None},
    {kVidPidCodes, Pid{0x595A}, "RZordPsWheel", WheelCentring::None},
    {kVidReflex, Pid{0x127E}, "ReflexPSWheel", WheelCentring::None},
};

[[nodiscard]] bool ids_match(const WheelRow& r, Vid vid, Pid pid) noexcept {
    return r.vid == vid && (r.pid == kAnyPid || r.pid == pid);
}

[[nodiscard]] bool is_wheel(const NodeFacts& node) noexcept {
    return std::ranges::any_of(kWheelRows, [&](const WheelRow& r) {
        if (!ids_match(r, node.vid, node.pid))
            return false;
        return r.name == nullptr || node.name.find(r.name) != std::string_view::npos;
    });
}

[[nodiscard]] std::optional<VidPidKey> interface_key(Vid vid, Pid pid) noexcept {
    if (vid == kAnyVid || pid == kAnyPid)
        return std::nullopt;
    return VidPidKey::of(vid, pid);
}

[[nodiscard]] ff_effect make_wheel_spring(WheelForce force) noexcept {
    ff_effect e{};
    e.type = FF_SPRING;
    os::FfEffectId{}.stamp_into(e);
    ff_condition_effect& c = e.u.condition[0];
    force.ff_level().saturate(c);
    c.right_coeff = std::numeric_limits<std::int16_t>::max();
    c.left_coeff = std::numeric_limits<std::int16_t>::max();
    e.u.condition[1] = c;
    return e;
}

void write_wheel_range(std::string_view sysfs, WheelRange range) noexcept {
    constexpr std::string_view kSysRoot = "/sys";
    constexpr std::string_view kRangeLeaf = "/device/range";
    if (!range.set() || sysfs.empty())
        return;
    infra::PathText path{};
    if (!path.assign(kSysRoot) || !path.append(sysfs) || !path.append(kRangeLeaf))
        return;
    (void)os::write_small_file(path.c_str(), range.text().view());
}

}

bool DeviceRoleRules::enumerates_as(const DeviceRoleRules& other) const noexcept {
    return std::ranges::equal(keyboard_joysticks.listed(), other.keyboard_joysticks.listed())
        && jamma == other.jamma
        && jamma2 == other.jamma2
        && wheel_force == other.wheel_force
        && wheel_range == other.wheel_range;
}

DeviceRoleRules parse_role_rules(const ConfigValues& v) noexcept {
    DeviceRoleRules out{};
    out.keyboard_joysticks = KeyList::of_cfg(v.keyboard_as_joystick);
    out.kbd_nomouse = v.kbd_nomouse != 0;
    out.jamma = interface_key(Vid{v.jamma_vid}, Pid{v.jamma_pid});
    out.jamma2 = interface_key(Vid{v.jamma2_vid}, Pid{v.jamma2_pid});
    out.wheel_force = WheelForce::clamped(v.wheel_force);
    out.wheel_range = WheelRange::clamped(v.wheel_range);
    return out;
}

WheelCentring wheel_centring_of(VidPidKey device) noexcept {
    for (const WheelRow& r : kWheelRows)
        if (ids_match(r, device.vid(), device.pid()))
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

void apply_wheel_setup(InputDevice& d, const DeviceRoleRules& rules) noexcept {
    switch (wheel_centring_of(VidPidKey::of(d.identity().vid, d.identity().pid))) {
        case WheelCentring::None:
            return;
        case WheelCentring::Autocentre:
            (void)d.set_autocentre(rules.wheel_force);
            break;
        case WheelCentring::Spring:
            (void)d.hold_spring(make_wheel_spring(rules.wheel_force));
            break;
    }
    write_wheel_range(d.sysfs(), rules.wheel_range);
}

}
