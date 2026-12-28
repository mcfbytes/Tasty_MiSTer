// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "proto/link/joystick_port.h"
#include "proto/user_io/rumble_motors.h"
#include "svc/input/device_match.h"
#include "svc/input/dial_report.h"
#include "svc/input/input_device.h"
#include "svc/input/deadzone_rule.h"
#include "svc/input/device_table.h"
#include "svc/input/hotplug_watch.h"
#include "svc/input/input_counters.h"
#include "svc/input/no_merge_rule.h"
#include "svc/input/input_rules_cell.h"
#include "svc/input/map_basis.h"
#include "svc/input/player_slots.h"
#include "svc/input/pointer_rules.h"
#include "svc/input/role_fold.h"
#include "svc/input/rumble_out.h"
#include "svc/input/touchpad_gun.h"
#include "svc/input/wheel_force_out.h"
#include "svc/types.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::svc::input {

class InputService final : public IRumbleOut, public IWheelForceOut {
    TASTY_SEAT_RESIDENT(Input);

public:
    static constexpr bool kBornGrabbed = true;

    [[nodiscard]] static Ex<InputService> open(std::string_view input_dir);

    void install(DeviceTable& incoming) noexcept;

    void apply_deadzone_rules(std::span<const DeadzoneRule> rows, DpadThreshold edge) noexcept;

    HotplugWatch& hotplug() noexcept { return hotplug_; }

    const HotplugWatch& hotplug() const noexcept { return hotplug_; }

    std::span<InputDevice> devices() noexcept { return table_.devices; }

    std::span<const InputDevice> devices() const noexcept { return table_.devices; }

    JoyMask joy_mask(PlayerIndex player) const;

    [[nodiscard]] AnalogXy stick(PlayerIndex player, StickIndex which) const noexcept;

    [[nodiscard]] DialReport take_dials(PlayerIndex player) noexcept;

    PlayerSlots& players() noexcept { return players_; }

    [[nodiscard]] std::optional<PlayerIndex> player_of(const InputDevice& dev) const;

    [[nodiscard]] Ex<infra::Tally> on_fd_ready(int fd);

    Generation devices_generation() const noexcept { return devices_gen_; }

    proto::MouseButtons mouse_button_level() const noexcept;

    [[nodiscard]] HeldKeys held_key_level() const noexcept;

    void claim_held() noexcept;

    [[nodiscard]] bool withhold_claimed() noexcept;

    void expect_maps(const MapBasis& wanted) noexcept { wanted_maps_ = wanted; }

    void forget_held(int fd) noexcept;

    bool grabbed() const noexcept { return grabbed_; }

    void set_pointer_rules(PointerRules rules) noexcept { pointer_rules_ = rules; }

    void note_osd(bool up) noexcept { osd_up_ = up; }

    void set_cfg_rumble(bool on) noexcept { cfg_rumble_ = on; }

    void show_lights(LockLeds level) noexcept;

    void set_player_locks(PlayerLocks locks) noexcept;

    void set_unique_mapping(KeyList rows) noexcept;

    void reset_players() noexcept;

    [[nodiscard]] bool hold_out(std::optional<KeyHash> key) noexcept;

    [[nodiscard]] bool set_kbd_emu(KbdEmu mode) noexcept;

    [[nodiscard]] KbdEmu kbd_emu() const noexcept { return kbd_emu_; }

    [[nodiscard]] RumblePadSet rumble_pads() const noexcept override;
    [[nodiscard]] RumbleApply rumble(
        PlayerIndex player,
        proto::user_io::RumbleMotors motors
    ) noexcept override;

    [[nodiscard]] PlayerMask wheel_players() const noexcept override;
    void drive_wheels(
        PlayerIndex player,
        const proto::user_io::WheelForces& forces,
        WheelForce strength
    ) noexcept override;
    void release_wheels(PlayerMask but, WheelForce strength) noexcept override;

    [[nodiscard]] bool touchpad_touched(const InputDevice& node) const noexcept;

    [[nodiscard]] bool toggle_touchpad_gun(const InputDevice& node) noexcept;

    const InputCounters& counters() const noexcept { return counters_; }

private:
    friend struct InputServiceTestAccess;

    explicit InputService(HotplugWatch watch) noexcept : hotplug_(std::move(watch)) {}

    void note_report(InputDevice& dev);
    void recompute_joy_masks();

    void fold_sticks(const InputDevice& dev);

    void fold_dials(const InputDevice& dev);

    void brief_dials_(InputDevice& dev) const noexcept;

    void maybe_assign_slot(InputDevice& dev);

    [[nodiscard]] bool held_out_(const InputDevice& dev) const noexcept;

    [[nodiscard]] std::optional<PlayerIndex> locked_player(const InputDevice& dev) const noexcept;

    void refresh_slot_census() noexcept;

    void resume_held_(DeviceTable& outgoing) noexcept;

    DeviceTable table_{};

    std::optional<MapBasis> wanted_maps_{};
    PlayerSlots players_;
    PlayerSlots dial_players_;
    HotplugWatch hotplug_;

    bool grabbed_ = kBornGrabbed;
    bool cfg_rumble_ = true;
    PlayerLocks locks_{};
    KeyList unique_rows_{};
    std::optional<KeyHash> held_key_{};
    KbdEmu kbd_emu_ = KbdEmu::Off;
    Generation devices_gen_{};
    PlayerMasks joy_mask_{};

    struct PlayerSticks {
        infra::IndexedArray<AnalogXy, kSticks.size(), StickIndex> level{};
    };

    infra::IndexedArray<PlayerSticks, kMaxPlayers, PlayerIndex> sticks_{};
    infra::IndexedArray<DialReport, kMaxPlayers, PlayerIndex> dials_{};
    PointerRules pointer_rules_{};
    TouchpadGuns touchpad_guns_{};
    bool osd_up_ = false;
    InputCounters counters_{};
};

}
