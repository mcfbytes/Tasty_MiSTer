// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/input_service.h"

#include <algorithm>
#include <utility>

#include "infra/prelude.h"
#include "input_rules.h"
#include "proto/joy_bits.h"
#include "svc/input/fnv1a_32.h"
#include "svc/input/jamma_panel.h"

namespace mister::svc::input {

namespace {

constexpr std::uint32_t kPadBoundaryByte = 0xFFu;

[[nodiscard]] bool overlays(const InputDevice& d) noexcept {
    return quirk_traits(d.quirk()).pdsp;
}

[[nodiscard]] bool feeds_players(const InputDevice& d) noexcept {
    return !d.is_mouse() || overlays(d);
}

}

PadSignature PadSignature::folded(std::string_view next_key) const noexcept {
    const std::uint32_t seed = is_bound() ? v : kFnvOffsetBasis;
    const std::uint32_t boundary_fold = fnv1a_32(next_key, seed) ^ kPadBoundaryByte;
    const std::uint32_t signature = boundary_fold * kFnvPrime;
    return PadSignature{signature != 0u ? signature : 1u};
}

void InputService::refresh_slot_census() noexcept {
    std::uint32_t bound = 0;
    PlayerMask live{};
    for (const InputDevice& d : table_.devices) {
        if (const auto s = players_.slot_of(d.identity())) {
            ++bound;
            live = live.with(*s);
        }
    }
    counters_.set_bound(bound, live);

    std::uint32_t ghosts = 0;
    for (const PlayerIndex player : kPlayers) {
        const KeyHash h = players_.hash_at(player);
        counters_.set_slot_hash(player, h);
        counters_.set_dial_hash(player, dial_players_.hash_at(player));
        if (h.is_bound() && !live.contains(player))
            ++ghosts;
    }
    counters_.set_ghosts(ghosts);
}

Ex<InputService> InputService::open(std::string_view input_dir) {
    auto watch = HotplugWatch::open(input_dir);
    if (!watch)
        return std::unexpected(watch.error());
    return InputService{std::move(*watch)};
}

void InputService::install(DeviceTable& incoming) noexcept {
    std::swap(table_, incoming);
    for (InputDevice& d : incoming.devices) {
        if (!d.release_for_handover())
            counters_.note_grab_failure();
    }
    for (InputDevice& d : table_.devices) {
        if (grabbed_ && !d.set_grabbed(true))
            counters_.note_grab_failure();
        d.seed_held_keys();
    }
    resume_held_(incoming);
    devices_gen_ = devices_gen_.next();
    recompute_joy_masks();
    counters_.set_mapped(table_.mapped);
    refresh_slot_census();
    for (InputDevice& d : table_.devices) {
        brief_dials_(d);
        if (d.drain())
            note_report(d);
    }
}

void InputService::resume_held_(DeviceTable& outgoing) noexcept {
    for (InputDevice& before : outgoing.devices) {
        if (!feeds_players(before))
            continue;
        const auto now = std::ranges::find_if(table_.devices, [&before](const InputDevice& d) {
            return d.facts().same_node_as(before.facts());
        });

        if (now == table_.devices.end() || !feeds_players(*now))
            continue;
        brief_dials_(before);
        if (!before.drain())
            continue;
        fold_dials(before);
        now->resume_from(before);
    }
}

void InputService::brief_dials_(InputDevice& dev) const noexcept {
    dev.engines().spinner.set_rules(pointer_rules_);
    dev.engines().madcatz.note_osd(osd_up_);
    if (dev.of_touchpad_pad())
        dev.brief_touchpad(
            {.on = touchpad_guns_.holds(PlayerSlots::hash_of(dev.identity())), .osd_up = osd_up_}
        );
}

bool InputService::touchpad_touched(const InputDevice& node) const noexcept {
    if (!node.of_touchpad_pad())
        return false;
    const KeyHash pad = PlayerSlots::hash_of(node.identity());
    return std::ranges::any_of(table_.devices, [pad](const InputDevice& d) {
        return d.touchpad_touched() && PlayerSlots::hash_of(d.identity()) == pad;
    });
}

bool InputService::toggle_touchpad_gun(const InputDevice& node) noexcept {
    TASTY_SEAT_BODY(InputService);
    return touchpad_guns_.toggle(PlayerSlots::hash_of(node.identity()));
}

void InputService::claim_held() noexcept {
    for (InputDevice& d : table_.devices)
        d.claim_held();
}

bool InputService::withhold_claimed() noexcept {
    bool moved = false;
    for (InputDevice& d : table_.devices)
        moved = d.withhold_claimed() || moved;
    if (moved)
        recompute_joy_masks();
    return moved;
}

void InputService::apply_deadzone_rules(
    std::span<const DeadzoneRule> rows,
    DpadThreshold edge
) noexcept {
    for (InputDevice& d : table_.devices) {
        d.set_dpad_threshold(edge);
        d.set_deadzone(rules::deadzone_for(d.facts(), rows));
    }
}

proto::MouseButtons InputService::mouse_button_level() const noexcept {
    proto::MouseButtons level{};
    for (const InputDevice& d : table_.devices) {
        if (!d.is_mouse())
            continue;
        level = level.with(d.report().mouse_buttons);
    }
    return level;
}

HeldKeys InputService::held_key_level() const noexcept {
    HeldKeys level{};
    for (const InputDevice& d : table_.devices)
        level = level.with(d.key_level());
    return level;
}

void InputService::forget_held(int fd) noexcept {
    for (InputDevice& d : table_.devices)
        if (d.fd() == fd)
            d.forget_held();
}

Ex<infra::Tally> InputService::on_fd_ready(int fd) {
    if (fd < 0)
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    if (fd == hotplug_.fd()) {
        if (auto r = hotplug_.on_ready(); !r)
            return std::unexpected(r.error());
        return infra::Tally{};
    }
    for (InputDevice& d : table_.devices) {
        if (d.fd() != fd)
            continue;
        brief_dials_(d);
        auto n = d.drain();
        if (!n)
            return std::unexpected(n.error());
        note_report(d);
        return *n;
    }
    return std::unexpected(Error{Errc::not_found, ERR_SITE(), static_cast<std::uint32_t>(fd)});
}

void InputService::note_report(InputDevice& dev) {
    const DeviceReport& r = dev.report();

    counters_.note_drain(r);

    maybe_assign_slot(dev);

    if (r.buttons_changed || (!r.keys.empty() && role_reads_keys(dev, kbd_emu_)))
        recompute_joy_masks();
    if (r.stick_changed[kLeftStick] || r.stick_changed[kRightStick])
        fold_sticks(dev);
    if (!r.dials.empty())
        fold_dials(dev);
}

std::optional<PlayerIndex> InputService::player_of(const InputDevice& dev) const {
    return (overlays(dev) ? dial_players_ : players_).slot_of(dev.identity());
}

void InputService::fold_dials(const InputDevice& dev) {
    if (!feeds_players(dev) || held_out_(dev))
        return;
    if (const auto player = player_of(dev))
        dials_[*player] = dials_[*player].folded(dev.report().dials);
}

DialReport InputService::take_dials(PlayerIndex player) noexcept {
    TASTY_SEAT_BODY(InputService);
    const auto owed = dials_.find(player);
    return owed ? std::exchange(*owed, DialReport{}) : DialReport{};
}

void InputService::fold_sticks(const InputDevice& dev) {

    if (dev.is_mouse() || overlays(dev) || held_out_(dev))
        return;
    const auto slot = player_of(dev);
    if (!slot)
        return;
    const DeviceReport& r = dev.report();
    for (const StickIndex s : kSticks)
        if (r.stick_changed[s])
            sticks_[*slot].level[s] = r.stick[s];
}

AnalogXy InputService::stick(PlayerIndex player, StickIndex which) const noexcept {
    const auto sticks = sticks_.find(player);
    if (!sticks)
        return AnalogXy{};
    const auto level = sticks->level.find(which);
    return level ? *level : AnalogXy{};
}

void InputService::maybe_assign_slot(InputDevice& dev) {

    if (!feeds_players(dev) || held_out_(dev))
        return;
    if (player_of(dev))
        return;
    if (JammaPanel::of(dev.engines().role))
        return;
    const DeviceReport& r = dev.report();

    const bool overlay = overlays(dev);
    bool claim = overlay && (!r.keys.empty() || !r.dials.travel.none());

    const bool keys_claim = dev.engines().role.kind == RoleKind::KeyboardJoystick;
    for (std::size_t i = 0; i < r.keys.count() && !claim; ++i) {
        const KeyEvent& e = r.keys.at(i);
        if (!e.pressed || (e.code.is_key() && !keys_claim))
            continue;
        claim = dev.matches_sys_button(e.code);
    }
    if (!claim)
        return;
    PlayerSlots& slots = overlay ? dial_players_ : players_;

    auto slot = locked_player(dev);
    if (!slot) {

        PlayerMask live{};
        for (const InputDevice& d : table_.devices) {
            if (overlays(d) != overlay)
                continue;
            if (const auto s = player_of(d))
                live = live.with(*s);
        }
        slot = slots.first_free(live);
    }
    if (!slot)
        return;
    if (!slots.assign(dev.identity(), *slot))
        return;
    refresh_slot_census();
}

void InputService::recompute_joy_masks() {
    counters_.note_mask_recompute();
    for (JoyMask& m : joy_mask_)
        m = JoyMask{};
    for (const InputDevice& d : table_.devices) {

        if (!feeds_players(d) || held_out_(d))
            continue;
        if (fold_roles(d, kbd_emu_, joy_mask_))
            continue;
        const auto slot = player_of(d);
        if (!slot)
            continue;
        joy_mask_[*slot] = joy_mask_[*slot].with(d.report().buttons);
    }
}

RumblePadSet InputService::rumble_pads() const noexcept {
    TASTY_SEAT_BODY(InputService);
    RumblePadSet out{};
    if (!cfg_rumble_)
        return out;
    for (const InputDevice& d : table_.devices) {
        if (!d.has_rumble() || d.is_mouse())
            continue;
        const auto s = players_.slot_of(d.identity());
        if (!s)
            continue;
        out.players = out.players.with(*s);

        out.pads[*s] = out.pads[*s].folded(PlayerSlots::key_of(d.identity()));
    }
    return out;
}

RumbleApply InputService::rumble(PlayerIndex player, proto::user_io::RumbleMotors motors) noexcept {
    TASTY_SEAT_BODY(InputService);

    if (!cfg_rumble_ && motors != proto::user_io::RumbleMotors{})
        return RumbleApply::NoDevice;
    RumbleApply out = RumbleApply::NoDevice;
    for (InputDevice& d : table_.devices) {
        if (!d.has_rumble() || d.is_mouse())
            continue;
        const auto s = players_.slot_of(d.identity());
        if (!s || *s != player)
            continue;
        if (!d.set_rumble(motors)) {
            out = RumbleApply::Failed;
        } else if (out == RumbleApply::NoDevice) {
            out = RumbleApply::Applied;
        }
    }
    return out;
}

PlayerMask InputService::wheel_players() const noexcept {
    TASTY_SEAT_BODY(InputService);
    PlayerMask out{};
    if (!cfg_rumble_)
        return out;
    for (const InputDevice& d : table_.devices) {
        if (!d.has_wheel_force())
            continue;
        if (const auto s = players_.slot_of(d.identity()))
            out = out.with(*s);
    }
    return out;
}

void InputService::drive_wheels(
    PlayerIndex player,
    const proto::user_io::WheelForces& forces,
    WheelForce strength
) noexcept {
    TASTY_SEAT_BODY(InputService);
    if (!cfg_rumble_)
        return;
    for (InputDevice& d : table_.devices)
        if (d.has_wheel_force() && players_.slot_of(d.identity()) == player)
            d.drive_wheel(forces, strength);
}

void InputService::release_wheels(PlayerMask but, WheelForce strength) noexcept {
    TASTY_SEAT_BODY(InputService);
    for (InputDevice& d : table_.devices) {
        if (!d.has_wheel_force())
            continue;
        const auto s = players_.slot_of(d.identity());
        if (!s || !but.contains(*s))
            d.release_wheel(strength);
    }
}

void InputService::show_lights(LockLeds level) noexcept {
    TASTY_SEAT_BODY(InputService);
    for (InputDevice& d : table_.devices)
        d.show_lights(level);
}

JoyMask InputService::joy_mask(PlayerIndex player) const {
    const auto mask = joy_mask_.find(player);
    if (!mask)
        return JoyMask{};
    return !wanted_maps_ || table_.basis == *wanted_maps_ ? *mask : mask->only(proto::kJoyMove);
}

std::optional<PlayerIndex> InputService::locked_player(const InputDevice& dev) const noexcept {
    if (locks_.empty())
        return std::nullopt;
    const DeviceIdentity& id = dev.identity();
    const UniqueMapName unique = forced_unique_name(id, unique_rows_);
    return locks_.player_for(
        PlayerLocks::Probe{.id = id.merge_id, .sysfs = dev.facts().sysfs, .unique = unique.view()}
    );
}

void InputService::set_player_locks(PlayerLocks locks) noexcept {
    locks_ = locks;
}

void InputService::set_unique_mapping(KeyList rows) noexcept {
    unique_rows_ = rows;
}

bool InputService::set_kbd_emu(KbdEmu mode) noexcept {
    TASTY_SEAT_BODY(InputService);
    if (mode == kbd_emu_)
        return false;
    kbd_emu_ = mode;
    recompute_joy_masks();
    return true;
}

bool InputService::held_out_(const InputDevice& dev) const noexcept {
    return held_key_ && PlayerSlots::hash_of(dev.identity()) == *held_key_;
}

bool InputService::hold_out(std::optional<KeyHash> key) noexcept {
    if (key == held_key_)
        return false;
    held_key_ = key;
    for (const InputDevice& d : table_.devices) {
        if (!held_out_(d))
            continue;
        if (const auto s = players_.slot_of(d.identity()))
            sticks_[*s] = PlayerSticks{};
    }
    recompute_joy_masks();
    return true;
}

void InputService::reset_players() noexcept {
    players_.reset();
    dial_players_.reset();
    for (PlayerSticks& s : sticks_)
        s = PlayerSticks{};
    for (DialReport& d : dials_)
        d = DialReport{};
    recompute_joy_masks();
    refresh_slot_census();
}

}
