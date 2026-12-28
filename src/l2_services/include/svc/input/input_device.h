// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <linux/input.h>

#include <array>
#include <bitset>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/evdev.h"
#include "os/ff_effect_id.h"
#include "proto/user_io/rumble_motors.h"
#include "svc/input/analog_xy.h"
#include "svc/input/axis_cal.h"
#include "svc/input/axis_position.h"
#include "svc/input/axis_slot.h"
#include "svc/input/button_map.h"
#include "svc/input/device_engines.h"
#include "svc/input/device_facts.h"
#include "svc/input/device_identity.h"
#include "svc/input/device_report.h"
#include "svc/input/held_keys.h"
#include "svc/input/key_hold.h"
#include "svc/input/mousedev_packet.h"
#include "svc/input/osd_combo.h"
#include "svc/input/quirk_id.h"
#include "svc/input/force_channel.h"
#include "svc/input/touchpad_gun.h"
#include "svc/input/rumble_channel.h"
#include "svc/input/stick_cal.h"
#include "svc/input/stick_reach.h"
#include "svc/input/stick_route.h"
#include "svc/input/stick_state.h"
#include "svc/types.h"

namespace mister::svc::input {

class IAnalogReshape;

inline constexpr unsigned kAxisCount = 64;
using AxisTable = std::array<AxisCal, kAxisCount>;

using AxisSlots = infra::IndexedArray<AxisSlot, kAxisCount, AxisPosition>;

using KeyCodeBits = std::bitset<KEY_CNT>;
using AbsCodeBits = std::bitset<ABS_CNT>;

inline constexpr EvdevCode kKeyEmuBase{EvdevCode::kKeyEmuBase};

static_assert(
    kDownWords * 64u == 896u && 896u > EvdevCode::kKeyEmuBase + 2u * (kAxisCount - 1u) + 1u,
    "hold_ must hold every KEY_EMU synthetic axis code "
    "(input.cpp:6113): 768 + 2*63 + 1 = 895"
);

struct DeviceMaps {
    TASTY_SEAT_EXEMPT(component);
    std::optional<WireWords> wire{};
    SysWords sys{};
    WireWords menu{};

    const SysWords& install_sys(const SysWords& words) noexcept;

    void set_menu(WireWords m) noexcept { menu = m; }

    std::span<const PackedKeys> wire_view() const noexcept;

    bool wire_present() const noexcept { return wire.has_value(); }
};

static_assert(
    std::is_trivially_copyable_v<DeviceMaps>,
    "the map trio crosses the T-DIAG -> T-INPUT handover by value"
);

class InputDevice {
    TASTY_SEAT_EXEMPT(component);

public:
    [[nodiscard]] static Ex<InputDevice> open(std::string_view devnode);

    enum class ImpsPromotion : std::uint8_t { Promoted, WriteRefused, NoAck };
    [[nodiscard]] ImpsPromotion promote_imps() noexcept;

    int fd() const noexcept { return ev_.fd(); }

    const std::string& devnode() const noexcept { return facts_.devname; }

    bool is_mouse() const noexcept { return facts_.mouse; }

    const std::string& uniq() const noexcept { return facts_.uniq; }

    void set_uniq(std::string_view u) { facts_.uniq = u; }

    const std::string& mac() const noexcept { return facts_.mac; }

    const std::string& sysfs() const noexcept { return facts_.sysfs; }

    DeviceFacts& facts() noexcept { return facts_; }

    const DeviceFacts& facts() const noexcept { return facts_; }

    const DeviceIdentity& identity() const noexcept { return facts_.id; }

    DeviceIdentity& identity() noexcept { return facts_.id; }

    QuirkId quirk() const noexcept { return facts_.quirk; }

    void set_quirk(QuirkId q) noexcept { facts_.quirk = q; }

    bool mod() const noexcept { return mod_; }

    void set_mod(bool on) noexcept { mod_ = on; }

    bool grabbed() const noexcept { return grabbed_; }

    const AxisCal& axis(EvdevCode code) const;

    [[nodiscard]] const KeyCodeBits& key_bits() const noexcept { return key_bits_; }

    [[nodiscard]] const AbsCodeBits& abs_bits() const noexcept { return abs_bits_; }

    [[nodiscard]] HeldKeys core_keys() const noexcept { return hold_.for_core(); }

    [[nodiscard]] HeldKeys key_level() const noexcept { return hold_.down().with(held_at_open_); }

    void seed_held_keys() noexcept;

    void forget_held() noexcept;

    void claim_presses() noexcept;

    void claim_held() noexcept { hold_.claim_all(); }

    [[nodiscard]] bool withhold_claimed() noexcept;

    void declare_hat() noexcept;

    void resume_from(const InputDevice& before) noexcept;

    void install_joy_map(const WireWords& words) noexcept { maps_.wire = words; }

    bool has_joy_map() const noexcept { return maps_.wire_present(); }

    std::span<const PackedKeys> joy_map() const noexcept { return maps_.wire_view(); }

    void install_sys_map(const SysWords& words) noexcept;

    const SysWords& sys_map() const noexcept { return maps_.sys; }

    std::span<const PackedKeys> menu_map() const noexcept { return maps_.menu; }

    [[nodiscard]] JoyMask menu_buttons_of(const HeldKeys& down) const noexcept;
    bool matches_sys_button(EvdevCode code) const noexcept;

    [[nodiscard]] JoyMask osd_combo_buttons() const noexcept;
    bool has_nonzero_joy_map() const noexcept;

    [[nodiscard]] MapOrigin map_origin() const noexcept { return map_origin_; }

    void set_map_origin(MapOrigin origin) noexcept { map_origin_ = origin; }

    [[nodiscard]] DeviceEngines& engines() noexcept { return engines_; }

    [[nodiscard]] const DeviceEngines& engines() const noexcept { return engines_; }

    void set_deadzone(Deadzone dz) noexcept { deadzone_ = dz; }

    Deadzone deadzone() const noexcept { return deadzone_; }

    void set_dpad_threshold(DpadThreshold edge) noexcept { dpad_threshold_ = edge; }

    void set_reshape(infra::OptRef<const IAnalogReshape> r) noexcept { reshape_ = r; }

    void set_stick_reach(StickReach r) noexcept { reach_ = r; }

    StickReach stick_reach() const noexcept { return reach_; }

    infra::OptRef<const IAnalogReshape> reshape() const noexcept { return reshape_; }

    [[nodiscard]] Ex<infra::Tally> drain();

    const DeviceReport& report() const noexcept { return report_; }

    [[nodiscard]] Ex<void> set_grabbed(bool on);

    bool has_rumble() const noexcept { return rumble_.capable(); }

    [[nodiscard]] Ex<void> set_rumble(proto::user_io::RumbleMotors motors) {
        return rumble_.play(ev_, facts_.quirk, motors);
    }

    [[nodiscard]] Ex<void> set_autocentre(WheelForce force) const noexcept {
        return ev_.set_autocentre(force.ff_level());
    }

    [[nodiscard]] Ex<void> hold_spring(const ff_effect& spring) noexcept;

    [[nodiscard]] bool has_wheel_force() const noexcept { return force_.capable(); }

    void drive_wheel(const proto::user_io::WheelForces& forces, WheelForce strength) noexcept;
    void release_wheel(WheelForce strength) noexcept;

    void brief_touchpad(TouchpadGun::Brief brief) noexcept { touchpad_.brief = brief; }

    [[nodiscard]] bool touchpad_touched() const noexcept { return touchpad_.touched; }

    [[nodiscard]] bool of_touchpad_pad() const noexcept {
        return facts_.quirk == QuirkId::Ds4 || facts_.quirk == QuirkId::Ds4Touch;
    }

    void show_lights(LockLeds level) noexcept;

    [[nodiscard]] bool release_for_handover() noexcept;

    InputDevice(InputDevice&&) noexcept = default;
    InputDevice& operator=(InputDevice&&) noexcept = default;
    InputDevice(const InputDevice&) = delete;
    InputDevice& operator=(const InputDevice&) = delete;

private:
    friend struct InputDeviceTestAccess;

    void mark_grabbed(bool on) noexcept { grabbed_ = on; }

    InputDevice() = default;
    void mark_down(EvdevCode code, bool on) noexcept;

    void refold_() noexcept;

    void push_key_edge(EvdevCode code, bool pressed) noexcept;

    struct HeldAs {
        EvdevCode key{};
    };

    void push_key_edge(HeldAs held, EvdevCode code, bool pressed) noexcept;
    void track_osd_combo(EvdevCode code, bool pressed) noexcept;
    void synth_axis(AxisPosition slot, EvdevCode code, AbsValue value) noexcept;

    void decode_key(const input_event& ev) noexcept;
    void decode_rel(const input_event& ev) noexcept;
    void decode_abs(const input_event& ev) noexcept;

    [[nodiscard]] EvdevCode named_key_(EvdevCode raw, bool pressed) noexcept;

    [[nodiscard]] bool takes_dial_axis_(EvdevCode code, AbsValue value) noexcept;

    [[nodiscard]] std::optional<StickAxis> stick_axis_(EvdevCode code) const noexcept;

    void move_stick_(
        StickAxis at,
        std::int32_t v,
        const AxisCal& cal,
        std::optional<AxisPosition> pos
    ) noexcept;

    void turn_wheel_(
        EvdevCode code,
        AbsValue value,
        const AxisCal& cal,
        std::optional<AxisPosition> pos
    ) noexcept;

    void note_paddle_(const AxisCal& declared, AbsValue value) noexcept;

    [[nodiscard]] Ex<infra::Tally> drain_mousedev();
    void decode_mousedev(const MousedevPacket& packet) noexcept;

    void close_drain_() noexcept;
    os::Evdev ev_{};
    DeviceFacts facts_{};

    [[nodiscard]] bool takes_touchpad_axis_(EvdevCode code, AbsValue value) noexcept;
    [[nodiscard]] HostCentring host_centring_(WheelForce strength) const noexcept;
    RumbleChannel rumble_{};
    ForceChannel force_{};
    TouchpadGun touchpad_{};
    WheelForce centred_at_{};
    os::FfEffectId spring_{};
    OsdCombo osd_{};
    bool mod_ = false;
    bool grabbed_ = false;
    bool has_lights_ = false;
    Deadzone deadzone_{};
    DpadThreshold dpad_threshold_{};
    infra::OptRef<const IAnalogReshape> reshape_;
    StickReach reach_ = StickReach::Symmetric;
    proto::MouseButtons mouse_buttons_{};
    bool keys_changed_ = false;

    DeviceMaps maps_{};
    MapOrigin map_origin_ = MapOrigin::Default;
    StickRoute stick_route_{};
    DeviceEngines engines_{};
    AxisSlots axes_{};
    KeyCodeBits key_bits_{};
    AbsCodeBits abs_bits_{};
    KeyHold hold_{};
    HeldKeys held_at_open_{};
    infra::IndexedArray<StickState, kSticks.size(), StickIndex> sticks_{};
    JoyMask joy_prev_{};
    JoyMask menu_prev_{};
    DeviceReport report_{};
};

}
