// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/launcher_key_bridge.h"

#include <linux/input-event-codes.h>

#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>

#include "proto/joy_bits.h"

namespace mister::app::input {

namespace {

struct PadKey {
    svc::JoyMask bit;
    svc::EvdevCode code;
};

constexpr std::array<PadKey, 12> kPadKeys{{
    {proto::kJoyUp, svc::EvdevCode{KEY_UP}},
    {proto::kJoyDown, svc::EvdevCode{KEY_DOWN}},
    {proto::kJoyLeft, svc::EvdevCode{KEY_LEFT}},
    {proto::kJoyRight, svc::EvdevCode{KEY_RIGHT}},
    {proto::kJoyBtn1, svc::EvdevCode{KEY_ENTER}},
    {proto::kJoyBtn2, svc::EvdevCode{KEY_ESC}},
    {proto::kJoyBtn3, svc::EvdevCode{KEY_SPACE}},
    {proto::kJoyBtn4, svc::EvdevCode{KEY_TAB}},
    {proto::kJoyL, svc::EvdevCode{KEY_PAGEUP}},
    {proto::kJoyR, svc::EvdevCode{KEY_PAGEDOWN}},
    {proto::kJoyL2, svc::EvdevCode{KEY_F1}},
    {proto::kJoyR2, svc::EvdevCode{KEY_BACKSPACE}},
}};

}

bool LauncherKeyBridge::set_active(bool on) noexcept {
    TASTY_SEAT_BODY(LauncherKeyBridge);
    if (on && !opened_) {
        if (out_.open()) {
            opened_ = true;
        } else {
            n_.open_failures.add();
            on = false;
        }
    }
    if (!on && active_)
        release_all_();

    if (on && !active_)
        pad_or_ = pad_any_();
    active_ = on;
    return active_;
}

svc::JoyMask LauncherKeyBridge::pad_any_() const noexcept {
    svc::JoyMask any{};
    for (const svc::JoyMask level : pad_level_)
        any = any.with(level);
    return any;
}

void LauncherKeyBridge::sync_(svc::EvdevCode code) noexcept {
    if (code == svc::EvdevCode{} || !code.is_key())
        return;
    bool want = held_.contains(code);
    for (const PadKey& k : kPadKeys)
        want = want || (k.code == code && pad_or_.any(k.bit));
    if (sent_.contains(code) == want)
        return;
    sent_ = want ? sent_.with(code) : sent_.without(code);
    inject_(code, want);
}

void LauncherKeyBridge::inject_(svc::EvdevCode code, bool down) noexcept {
    code.inject_into(out_, down);
}

void LauncherKeyBridge::key(svc::EvdevCode code, bool down) noexcept {
    TASTY_SEAT_BODY(LauncherKeyBridge);
    if (!active_ || code == svc::EvdevCode{} || !code.is_key())
        return;
    held_ = down ? held_.with(code) : held_.without(code);
    sync_(code);
    n_.keys.add();
}

void LauncherKeyBridge::pad(svc::DeviceSlot slot, svc::JoyMask level) noexcept {
    TASTY_SEAT_BODY(LauncherKeyBridge);
    const auto cell = pad_level_.find(slot);
    if (!cell)
        return;
    *cell = level;
    if (!active_)
        return;
    const svc::JoyMask any = pad_any_();
    const svc::JoyMask diff = any.differing(pad_or_);
    pad_or_ = any;
    for (const PadKey& k : kPadKeys) {
        if (!diff.any(k.bit))
            continue;
        sync_(k.code);
        n_.pad_keys.add();
    }
}

void LauncherKeyBridge::reseat_pad(svc::DeviceSlot slot, svc::JoyMask level) noexcept {
    TASTY_SEAT_BODY(LauncherKeyBridge);
    const auto cell = pad_level_.find(slot);
    if (!cell)
        return;
    *cell = level;
    if (!active_)
        return;
    const svc::JoyMask any = pad_any_();
    const svc::JoyMask gone = pad_or_.without(any);
    pad_or_ = any;
    for (const PadKey& k : kPadKeys)
        if (gone.any(k.bit))
            sync_(k.code);
}

void LauncherKeyBridge::release_all_() noexcept {
    KeyDownSet told = std::exchange(sent_, KeyDownSet{});
    held_ = {};
    while (const std::optional<svc::EvdevCode> code = told.pop_lowest()) {
        inject_(*code, false);
        n_.releases.add();
    }
}

}
