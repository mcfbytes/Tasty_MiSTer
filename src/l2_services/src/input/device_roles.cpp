// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/device_roles.h"

#include <algorithm>
#include <cstdint>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/prelude.h"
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
constexpr Vid kVidHori{0x0F0D};

constexpr VidPidKey kXboxElite2 = VidPidKey::of(Vid{0x045E}, Pid{0x0B00});

struct WheelRow {
    VidPidPattern ids;
    const char* name;
    WheelCentring centring;
    WheelAxes axes;
};

constexpr WheelAxes kThreePedals{
    .accel = EvdevCode{2},
    .brake = EvdevCode{5},
    .clutch = EvdevCode{1}
};
constexpr WheelAxes kNeGcon{.accel = EvdevCode{6}, .brake = EvdevCode{10}, .clutch = EvdevCode{2}};
constexpr WheelAxes kTwoPedals51{.accel = EvdevCode{5}, .brake = EvdevCode{1}};

constexpr WheelRow kWheelRows[] = {
    {{kVidLogitech, Pid{0xC299}}, nullptr, WheelCentring::Autocentre, kThreePedals},
    {{kVidLogitech, Pid{0xC29B}}, nullptr, WheelCentring::Autocentre, kThreePedals},
    {{kVidLogitech, Pid{0xC24F}}, nullptr, WheelCentring::Autocentre, kThreePedals},

    {{kVidLogitech, Pid{0xC294}}, nullptr, WheelCentring::Autocentre, {.combo = EvdevCode{1}}},
    {{kVidLogitech, Pid{0xC298}},
     nullptr,
     WheelCentring::Autocentre,
     {.accel = EvdevCode{1}, .brake = EvdevCode{5}}},
    {{kVidLogitech, Pid{0xC29A}},
     nullptr,
     WheelCentring::Autocentre,
     {.accel = EvdevCode{1}, .brake = EvdevCode{2}}},
    {{kVidFanatec, Pid{0x0004}}, nullptr, WheelCentring::Spring, kThreePedals},
    {{kVidFanatec, Pid{0x0006}}, nullptr, WheelCentring::Spring, kThreePedals},
    {{kVidFanatec, Pid{0x0007}}, nullptr, WheelCentring::Spring, kThreePedals},

    {{kVidGuillemot, Pid{0x0004}},
     nullptr,
     WheelCentring::Autocentre,
     {.steer = EvdevCode{8},
      .accel = EvdevCode{9},
      .brake = EvdevCode{10},
      .rest = PedalRest::AtMin}},

    {{kVidThrustmaster, Pid{0xB655}}, nullptr, WheelCentring::None, kTwoPedals51},
    {{kVidThrustmaster, Pid{0xB65B}}, nullptr, WheelCentring::None, kTwoPedals51},
    {{kVidThrustmaster, Pid{0xB66E}},
     nullptr,
     WheelCentring::None,
     {.accel = EvdevCode{5}, .brake = EvdevCode{1}, .clutch = EvdevCode{6}}},

    {{.vid = kVidArduino}, "RZordPsWheel", WheelCentring::None, kNeGcon},
    {{kVidPidCodes, Pid{0x595A}}, "RZordPsWheel", WheelCentring::None, kNeGcon},
    {{kVidReflex, Pid{0x127E}}, "ReflexPSWheel", WheelCentring::None, kNeGcon},

    {{kVidHori, Pid{0x015D}},
     nullptr,
     WheelCentring::None,
     {.accel = EvdevCode{1},
      .brake = EvdevCode{2},
      .clutch = EvdevCode{5},
      .rest = PedalRest::AtMin}},
};

[[nodiscard]] infra::OptRef<const WheelRow> wheel_row_of(const NodeFacts& node) noexcept {
    const VidPidKey key = VidPidKey::of(node.vid, node.pid);
    for (const WheelRow& r : kWheelRows) {
        if (!r.ids.matches(key))
            continue;
        if (r.name == nullptr || node.name.find(r.name) != std::string_view::npos)
            return infra::OptRef<const WheelRow>{r};
    }
    return infra::OptRef<const WheelRow>{};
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

std::optional<WheelAxes> wheel_axes_of(const NodeFacts& node) noexcept {
    const infra::OptRef<const WheelRow> row = wheel_row_of(node);
    return row ? std::optional<WheelAxes>{row->axes} : std::nullopt;
}

std::optional<QuirkId> classify_role(const DeviceRoleRules& rules, const NodeFacts& node) noexcept {
    const VidPidKey key = VidPidKey::of(node.vid, node.pid);
    if (wheel_row_of(node))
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
