// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/input/key_router.h"
#include "app/input/menu_code.h"

namespace mister::app::input {

namespace detail {

inline constexpr svc::EvdevCode kKeepPictureKey{28};
inline constexpr svc::EvdevCode kCancelPictureKey{1};
inline constexpr svc::EvdevCode kKeyTapeWindow{87};
inline constexpr svc::EvdevCode kKeyLeftMeta{125};
inline constexpr svc::EvdevCode kKeyRightMeta{126};
inline constexpr svc::EvdevCode kKeyLeftAlt{56};
inline constexpr svc::EvdevCode kKeyRightAlt{100};

inline bool is_pass_through_modifier(svc::EvdevCode code) noexcept {
    return code == kKeyLeftAlt
        || code == kKeyRightAlt
        || code == kKeyLeftMeta
        || code == kKeyRightMeta;
}

inline bool held_anywhere(const DeviceInputStates& devices, svc::EvdevCode code) noexcept {
    for (const DeviceInputState& state : devices) {
        if (state.ui_down.contains(code))
            return true;
    }
    return false;
}

inline bool gui_held(const DeviceInputStates& devices) noexcept {
    return held_anywhere(devices, kKeyLeftMeta) || held_anywhere(devices, kKeyRightMeta);
}

inline bool alt_held(const DeviceInputStates& devices) noexcept {
    return held_anywhere(devices, kKeyLeftAlt) || held_anywhere(devices, kKeyRightAlt);
}

struct HotkeyRule {
    svc::EvdevCode code;
    HotkeyGate gate;
    svc::EvdevCode crosses_as;
    std::optional<svc::EvdevCode> shifted_as;
    bool repeats = false;

    [[nodiscard]] constexpr svc::EvdevCode crossing(bool shifted) const noexcept {
        return shifted ? shifted_as.value_or(crosses_as) : crosses_as;
    }
};

inline constexpr svc::EvdevCode kKeyLeftShift{42};
inline constexpr svc::EvdevCode kKeyScrollLock{70};
inline constexpr svc::EvdevCode kKeySysRq{99};
inline constexpr svc::EvdevCode kKeyMute{113};
inline constexpr svc::EvdevCode kKeyVolumeDown{114};
inline constexpr svc::EvdevCode kKeyVolumeUp{115};
inline constexpr svc::EvdevCode kKeyPrint{210};
inline constexpr std::array<HotkeyRule, 5> kHotkeyRules{{
    {kKeySysRq, HotkeyGate::GuiHeld, kKeySysRq, kKeyPrint},
    {kKeyScrollLock, HotkeyGate::AltOrGuiUnlessCoreKeyboard, kKeySysRq, kKeyPrint},
    {kKeyMute, HotkeyGate::Always, kKeyMute, std::nullopt},
    {kKeyVolumeDown, HotkeyGate::Always, kKeyVolumeDown, std::nullopt, true},
    {kKeyVolumeUp, HotkeyGate::Always, kKeyVolumeUp, std::nullopt, true},
}};

inline bool hotkey_repeats(svc::EvdevCode code) noexcept {
    const auto rule = std::ranges::find(kHotkeyRules, code, &HotkeyRule::code);
    return rule != kHotkeyRules.end() && rule->repeats;
}

inline std::optional<KeyIntent> picture_end_of(svc::EvdevCode code, bool pressed) noexcept {
    if (!pressed)
        return std::nullopt;
    if (code == kKeepPictureKey)
        return KeyIntent::KeepPicture;
    if (code == kCancelPictureKey)
        return KeyIntent::CancelPicture;
    return std::nullopt;
}

inline proto::HidUsage hid_usage_of(svc::EvdevCode code) noexcept {
    return code.hid_usage();
}

}

inline void KeyRouter::bind(const cores::HostPolicy& policy) noexcept {
    forces_gui_f12_ = policy.forces_gui_f12;
    key_policy_ = policy.keys;
    gui_latched_ = false;
}

inline bool KeyRouter::is_osd_toggle_(
    svc::EvdevCode code,
    const DeviceInputStates& devices
) const noexcept {
    if (code == kKeyMenu)
        return true;
    if (code != kKeyF12)
        return false;
    if (!f12_mod_needed_ && !forces_gui_f12_)
        return true;
    return detail::gui_held(devices);
}

inline KeyIntent KeyRouter::menu_intent_(const DeviceInputStates& devices) const noexcept {
    if (detail::alt_held(devices))
        return KeyIntent::MenuWithAlt;
    if (f12_mod_needed_ || forces_gui_f12_)
        return KeyIntent::Key;
    return detail::gui_held(devices) ? KeyIntent::MenuWithWin : KeyIntent::Key;
}

inline bool KeyRouter::gate_open_(
    detail::HotkeyGate gate,
    bool core_owns_keyboard,
    const DeviceInputStates& devices
) noexcept {
    switch (gate) {
        case detail::HotkeyGate::Always:
            break;
        case detail::HotkeyGate::GuiHeld:
            return detail::gui_held(devices);
        case detail::HotkeyGate::AltOrGuiUnlessCoreKeyboard:
            return !core_owns_keyboard && (detail::alt_held(devices) || detail::gui_held(devices));
    }
    return true;
}

inline std::optional<svc::EvdevCode> KeyRouter::hotkey_of_(
    svc::input::KeyEvent edge,
    bool core_owns_keyboard,
    const DeviceInputStates& devices
) noexcept {
    using namespace detail;
    const svc::EvdevCode code = edge.code;
    const auto rule = std::ranges::find(kHotkeyRules, code, &HotkeyRule::code);
    if (rule == kHotkeyRules.end())
        return std::nullopt;
    const bool latched = hotkeys_down_.contains(code);
    const bool shifted = shifted_down_.contains(code);
    if (!edge.pressed) {
        if (!latched)
            return std::nullopt;
        hotkeys_down_ = hotkeys_down_.without(code);
        shifted_down_ = shifted_down_.without(code);
        return rule->crossing(shifted);
    }
    if (latched)
        return rule->crossing(shifted);
    if (!gate_open_(rule->gate, core_owns_keyboard, devices))
        return std::nullopt;
    hotkeys_down_ = hotkeys_down_.with(code);
    if (!rule->shifted_as || !held_anywhere(devices, kKeyLeftShift))
        return rule->crosses_as;
    shifted_down_ = shifted_down_.with(code);
    return rule->shifted_as;
}

inline void KeyRouter::note_withheld(
    const svc::input::DeviceReport& r,
    DeviceInputState& state
) noexcept {
    for (std::size_t i = 0; i < r.keys.count(); ++i) {
        const svc::input::KeyEvent e = r.keys.at(i);
        if (!e.pressed)
            state.ui_down = state.ui_down.without_or_unchanged(typed_code(e.code));
    }
}

template <class MenuSink>
void KeyRouter::route(
    const svc::input::DeviceReport& r,
    svc::DeviceSlot slot,
    const Ends& ends,
    DeviceInputStates& devices,
    MenuSink& menu
) {
    using namespace detail;

    const KeyFocus focus = ends.focus;
    const bool osd_visible = raises_osd_gate(focus);
    const bool core_owns_keyboard = ends.kbd.control_owned();
    KeyDownSet& ui_down = devices[slot].ui_down;
    for (std::size_t i = 0; i < r.keys.count(); ++i) {
        const svc::input::KeyEvent e = r.keys.at(i);
        const svc::EvdevCode code = typed_code(e.code);
        if (!code.is_key())
            continue;

        if (e.pressed != 0 && !ends.grabbed)
            continue;

        const bool ui_repeat = e.pressed != 0 && ui_down.contains(code);
        if (e.pressed != 0) {
            ui_down = ui_down.with(code);
        } else {
            ui_down = ui_down.without(code);
        }

        const RawKeyEdge ke{code, e.pressed != 0, KeyIntent::Key};

        if (const std::optional<svc::EvdevCode>
                as = hotkey_of_({code, ke.pressed}, core_owns_keyboard, devices)) {
            if (ui_repeat && !detail::hotkey_repeats(code))
                continue;
            const KeyIntent intent = ui_repeat ? KeyIntent::HotkeyRepeat : ke.intent;
            if (!menu.push_ui_edge(RawKeyEdge{*as, ke.pressed, intent}))
                break;
            continue;
        }
        if (is_osd_toggle_(code, devices)) {

            const RawKeyEdge tog{menu_code(code), ke.pressed, menu_intent_(devices)};
            if (!ui_repeat && !menu.push_ui_edge(tog))
                break;
            continue;
        }
        if (osd_visible) {
            if (!ui_repeat && !menu.push_ui_edge(ke))
                break;
            if (!is_pass_through_modifier(code))
                continue;
        }
        if (ends.bridge) {
            ends.bridge->key(code, ke.pressed != 0);
            continue;
        }

        if (code == kKeyTapeWindow && ke.pressed && !ui_repeat)
            (void)menu.push_ui_edge(RawKeyEdge{code, true, KeyIntent::CoreF11});

        if (ends.sink) {
            if (moves_picture(focus)) {
                if (const auto end = picture_end_of(code, ke.pressed)) {
                    if (!ui_repeat && !menu.push_ui_edge(RawKeyEdge{code, true, *end}))
                        break;
                    continue;
                }
            }
            if (!ui_repeat) {
                ends.sink->use_keys(
                    moves_picture(focus) ? cores::KeyUse::Picture : cores::KeyUse::Machine
                );
                ends.sink->key(code, ke.pressed, clock_.now());
                ends.tally.key_published();
            }
            continue;
        }

        if (key_policy_.gui_chords_own) {
            if (code == kKeyLeftMeta || code == kKeyRightMeta) {
                gui_latched_ = ke.pressed;
                continue;
            }
            if (gui_latched_)
                continue;
        }

        if (ends.kbd.key_event(hid_usage_of(code), ke.pressed != 0)) {
            ends.tally.key_published();
            ends.tally.key_emitted();
        }
    }
}

}
