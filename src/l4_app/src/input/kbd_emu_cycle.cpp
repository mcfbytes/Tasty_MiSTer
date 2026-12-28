// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/kbd_emu_cycle.h"

#include <linux/input.h>

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "svc/input/input_device.h"
#include "svc/input/role_fold.h"
#include "svc/types.h"

namespace mister::app::input {

namespace {

using svc::EvdevCode;
using svc::input::KbdEmu;

struct ModeKey {
    KbdEmuModeKey id;
    EvdevCode key;
    std::optional<KbdEmu> sets;
};

constexpr std::array<ModeKey, infra::ordinal(KbdEmuModeKey::kCount)> kModeKeys{{
    {KbdEmuModeKey::NumLock, EvdevCode{KEY_NUMLOCK}, std::nullopt},
    {KbdEmuModeKey::ScrollLock, EvdevCode{KEY_SCROLLLOCK}, std::nullopt},
    {KbdEmuModeKey::F17, EvdevCode{KEY_F17}, KbdEmu::Mouse},
    {KbdEmuModeKey::F18, EvdevCode{KEY_F18}, KbdEmu::Joy0},
    {KbdEmuModeKey::F19, EvdevCode{KEY_F19}, KbdEmu::Joy1},
    {KbdEmuModeKey::F20, EvdevCode{KEY_F20}, KbdEmu::Off},
}};

[[nodiscard]] infra::OptRef<const ModeKey> mode_key_of(EvdevCode code) noexcept {
    const auto at = std::ranges::find(kModeKeys, code, &ModeKey::key);
    if (at == kModeKeys.end())
        return std::nullopt;
    return infra::OptRef<const ModeKey>{*at};
}

[[nodiscard]] std::string_view notice_text(KbdEmu mode) noexcept {
    switch (mode) {
        case KbdEmu::Joy0:
            return "Kbd mode: Joystick 1";
        case KbdEmu::Joy1:
            return "Kbd mode: Joystick 2";
        case KbdEmu::Mouse:
            return "Kbd mode: Mouse";
        case KbdEmu::Off:
            break;
    }
    return "Kbd mode: Normal";
}

[[nodiscard]] bool is_pad_mode(KbdEmu mode) noexcept {
    return mode == KbdEmu::Joy0 || mode == KbdEmu::Joy1;
}

[[nodiscard]] bool maps_key(const svc::input::InputDevice& d, EvdevCode code) noexcept {
    for (const svc::input::PackedKeys w : d.joy_map())
        if (w.lo == code || w.hi == code)
            return true;
    return false;
}

}

bool ModeKeyGate::admits(KbdEmuModeKey key) const noexcept {
    if (!takes_modes || (core_owns_keyboard && !gui_held))
        return false;
    if (key == KbdEmuModeKey::NumLock)
        return !num_lock_own;
    if (key == KbdEmuModeKey::ScrollLock)
        return core_owns_keyboard || !(gui_held || alt_held);
    return true;
}

KbdEmu KbdEmuCycle::next_() const noexcept {
    switch (mode_) {
        case KbdEmu::Off:
            return skip_mouse_ || pads_only_ ? KbdEmu::Joy0 : KbdEmu::Mouse;
        case KbdEmu::Mouse:
            return KbdEmu::Joy0;
        case KbdEmu::Joy0:
            return KbdEmu::Joy1;
        case KbdEmu::Joy1:
            break;
    }
    return pads_only_ ? KbdEmu::Joy0 : KbdEmu::Off;
}

void KbdEmuCycle::on_core(bool keyboard_first) noexcept {
    pads_only_ = keyboard_first;
    mode_ = keyboard_first ? KbdEmu::Joy0 : KbdEmu::Off;
    notice_owed_ = keyboard_first;
}

void KbdEmuCycle::set_rules(svc::input::DeviceRoleRules rules) noexcept {
    skip_mouse_ = rules.kbd_nomouse;
}

bool KbdEmuCycle::on_report(const svc::input::InputDevice& d, const ModeKeyGate& gate) noexcept {
    took_mode_key_ = false;

    if (d.engines().role.kind == svc::input::RoleKind::KeyboardJoystick)
        return false;
    bool stepped = false;
    const svc::input::KeyEventBatch& keys = d.report().keys;
    for (std::size_t i = 0; i < keys.count(); ++i) {
        const svc::input::KeyEvent e = keys.at(i);
        const infra::OptRef<const ModeKey> mk = mode_key_of(e.code);
        if (!mk)
            continue;
        const bool was_held = held_.contains(mk->id);
        if (!e.pressed) {
            held_.remove(mk->id);
            typed_.remove(mk->id);
            if (was_held)
                took_mode_key_ = true;
            continue;
        }
        if (!was_held && (typed_.contains(mk->id) || !gate.admits(mk->id))) {
            typed_.insert(mk->id);
            continue;
        }
        took_mode_key_ = true;
        if (was_held)
            continue;
        held_.insert(mk->id);
        const KbdEmu next = mk->sets.value_or(next_());
        if (pads_only_ && !is_pad_mode(next))
            continue;
        mode_ = next;
        stepped = true;
    }
    if (stepped)
        notice_owed_ = true;
    return stepped;
}

bool KbdEmuCycle::takes_keys(const svc::input::InputDevice& d, bool osd_visible) const noexcept {
    if (took_mode_key_)
        return true;
    const svc::input::KeyEventBatch& keys = d.report().keys;
    for (std::size_t i = 0; i < keys.count(); ++i)
        if (svc::input::role_takes_key(d, keys.at(i).code))
            return true;
    if (osd_visible || !is_pad_mode(mode_) || d.engines().role.kind != svc::input::RoleKind::None)
        return false;
    for (std::size_t i = 0; i < keys.count(); ++i) {
        const EvdevCode code = keys.at(i).code;
        if (code.is_key() && maps_key(d, code))
            return true;
    }
    return false;
}

std::optional<svc::input::InputNotice> KbdEmuCycle::take_notice() noexcept {
    if (!notice_owed_)
        return std::nullopt;
    notice_owed_ = false;
    svc::input::InputNotice n{.kind = svc::input::InputNoticeKind::KbdEmu};
    (void)n.text.assign(notice_text(mode_));
    return n;
}

}
