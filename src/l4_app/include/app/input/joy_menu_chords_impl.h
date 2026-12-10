// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/input/joy_menu_chords.h"
#include "proto/link/joystick_port.h"
#include "svc/input/input_rules_cell.h"

namespace mister::app::input {

namespace detail {

inline constexpr svc::EvdevCode kKeyRight{106};
inline constexpr svc::EvdevCode kKeyLeft{105};
inline constexpr svc::EvdevCode kKeyUp{103};
inline constexpr svc::EvdevCode kKeyDown{108};
inline constexpr svc::EvdevCode kKeyEnter{28};
inline constexpr svc::EvdevCode kKeyBackspace{14};
inline constexpr svc::EvdevCode kKeyTab{15};
inline constexpr svc::EvdevCode kKeyMinus{12};
inline constexpr svc::EvdevCode kKeyEqual{13};
inline constexpr svc::EvdevCode kKeyGrave{41};
inline constexpr svc::EvdevCode kKeyBack{158};

inline constexpr svc::JoyMask kJoyRight{proto::kJoyRight};
inline constexpr svc::JoyMask kJoyLeft{proto::kJoyLeft};
inline constexpr svc::JoyMask kJoyUp{proto::kJoyUp};
inline constexpr svc::JoyMask kJoyDown{proto::kJoyDown};
inline constexpr svc::JoyMask kJoyBtn1{proto::kJoyBtn1};
inline constexpr svc::JoyMask kJoyBtn2{proto::kJoyBtn2};
inline constexpr svc::JoyMask kJoyBtn3{proto::kJoyBtn3};
inline constexpr svc::JoyMask kJoyBtn4{proto::kJoyBtn4};
inline constexpr svc::JoyMask kJoyL{proto::kJoyL};
inline constexpr svc::JoyMask kJoyR{proto::kJoyR};
inline constexpr svc::JoyMask kJoyR2{proto::kJoyR2};

inline constexpr svc::JoyMask kJoyChord = kJoyBtn1.with(kJoyBtn2);
inline constexpr svc::JoyMask kJoyChordTriple = kJoyChord.with(kJoyBtn3);

inline std::optional<svc::EvdevCode> joy_menu_key(svc::JoyMask mask) noexcept {
    if (mask == kJoyRight)
        return kKeyRight;
    if (mask == kJoyLeft)
        return kKeyLeft;
    if (mask == kJoyUp)
        return kKeyUp;
    if (mask == kJoyDown)
        return kKeyDown;
    if (mask == kJoyBtn1)
        return kKeyEnter;
    if (mask == kJoyBtn2)
        return kKeyBack;
    if (mask == kJoyBtn3)
        return kKeyBackspace;
    if (mask == kJoyBtn4)
        return kKeyTab;
    if (mask == kJoyL)
        return kKeyMinus;
    if (mask == kJoyR)
        return kKeyEqual;
    if (mask == kJoyR2)
        return kKeyGrave;
    return std::nullopt;
}

inline svc::JoyMask confirm_swapped(svc::JoyMask mask) noexcept {
    svc::JoyMask out = mask.without(kJoyChord);
    if (mask.any(kJoyBtn1))
        out = out.with(kJoyBtn2);
    if (mask.any(kJoyBtn2))
        out = out.with(kJoyBtn1);
    return out;
}

inline bool is_ini_direction(svc::JoyMask mask) noexcept {
    return mask == kJoyRight || mask == kJoyLeft || mask == kJoyUp || mask == kJoyDown;
}

}

template <class MenuSink>
void JoyMenuChords::publish_joy_menu(
    const svc::input::DeviceReport& r,
    svc::DeviceSlot slot,
    KeyFocus focus,
    bool suppressed,
    svc::JoyMask& prev_menu,
    MenuSink& sink
) {
    using namespace detail;
    const bool osd_visible = raises_osd_gate(focus);

    const bool east = confirm_ == svc::input::MenuConfirm::East;
    const svc::JoyMask now = east ? confirm_swapped(r.menu_buttons) : r.menu_buttons;
    const svc::JoyMask prev = east ? confirm_swapped(prev_menu) : prev_menu;
    prev_menu = r.menu_buttons;
    if (launcher_keys_)
        launcher_keys_->pad(slot, r.menu_buttons);

    if (suppressed || !osd_visible) {
        osdbtn_ = {};
        return;
    }

    svc::JoyMask diff = now.differing(prev);
    while (!diff.empty()) {
        const svc::JoyMask bit = diff.lowest();
        diff = diff.without(bit);
        const bool press = now.any(bit);

        svc::JoyMask mask = bit.without(kJoyBtn3);
        if (press) {
            osdbtn_ = osdbtn_.with(mask);
            if (mask.any(kJoyChord) && osdbtn_.only(kJoyChord) == kJoyChord) {
                osdbtn_ = osdbtn_.with(kJoyBtn3);
                mask = kJoyBtn3;
            }
        } else {
            const svc::JoyMask old = osdbtn_;
            osdbtn_ = osdbtn_.without(mask);
            if (mask.any(kJoyChord)) {
                if (old.only(kJoyChordTriple) == kJoyChordTriple) {
                    mask = kJoyBtn3;
                } else if (old.any(kJoyBtn3)) {
                    if (!osdbtn_.any(kJoyChord))
                        osdbtn_ = osdbtn_.without(kJoyBtn3);
                    mask = {};
                }
            }
            if (mask.any(kJoyBtn2) && !old.any(kJoyBtn2))
                mask = {};
        }

        if (press
            && focus == KeyFocus::MenuIniSwitch
            && osdbtn_.any(kJoyBtn2)
            && is_ini_direction(mask)) {
            const std::optional<svc::EvdevCode> dir = joy_menu_key(mask);
            if (!dir)
                continue;
            osdbtn_ = {};
            if (!sink.push_joy_menu_edge(RawKeyEdge{*dir, true, KeyIntent::IniSwitch}))
                break;
            continue;
        }

        const std::optional<svc::EvdevCode> code = joy_menu_key(mask);
        if (!code)
            continue;

        if (!sink.push_joy_menu_edge(RawKeyEdge{*code, press, KeyIntent::Key}))
            break;
    }
}

}
