// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "app/input/key_router.h"

namespace mister::app::input {

namespace detail {

inline constexpr svc::EvdevCode kKeyF12{88};
inline constexpr svc::EvdevCode kKeyMenu{139};
inline constexpr svc::EvdevCode kKeyLeftMeta{125};
inline constexpr svc::EvdevCode kKeyRightMeta{126};

inline bool is_pass_through_modifier(svc::EvdevCode code) noexcept {
    constexpr svc::EvdevCode kKeyLeftAlt{56};
    constexpr svc::EvdevCode kKeyRightAlt{100};
    return code == kKeyLeftAlt
        || code == kKeyRightAlt
        || code == kKeyLeftMeta
        || code == kKeyRightMeta;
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
    if (code == detail::kKeyMenu)
        return true;
    if (code != detail::kKeyF12)
        return false;
    if (!f12_mod_needed_ && !forces_gui_f12_)
        return true;
    for (const DeviceInputState& state : devices) {
        if (state.ui_down.contains(detail::kKeyLeftMeta)
            || state.ui_down.contains(detail::kKeyRightMeta))
            return true;
    }
    return false;
}

template <class MenuSink>
void KeyRouter::route(
    const svc::input::DeviceReport& r,
    svc::DeviceSlot slot,
    KeyFocus focus,
    bool bridging,
    DeviceInputStates& devices,
    MenuSink& menu
) {
    using namespace detail;

    const bool osd_visible = raises_osd_gate(focus);
    KeyDownSet& ui_down = devices[slot].ui_down;
    for (std::size_t i = 0; i < r.keys.count(); ++i) {
        const svc::input::KeyEvent e = r.keys.at(i);

        const svc::EvdevCode code = e.code;
        if (!code.is_key())
            continue;

        if (e.pressed != 0 && !svc_.grabbed())
            continue;

        const bool ui_repeat = e.pressed != 0 && ui_down.contains(code);
        if (e.pressed != 0) {
            ui_down = ui_down.with(code);
        } else {
            ui_down = ui_down.without(code);
        }

        const RawKeyEdge ke{code, e.pressed != 0, KeyIntent::Key};
        if (is_osd_toggle_(code, devices)) {

            const RawKeyEdge tog{kKeyF12, ke.pressed, ke.intent};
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
        if (bridging) {
            launcher_keys_->key(code, ke.pressed != 0);
            continue;
        }

        if (sink_) {
            if (!ui_repeat) {
                sink_->key(code, ke.pressed, clock_.now());
                tally_.key_published();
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

        if (kbd_.key_event(hid_usage_of(code), ke.pressed != 0)) {
            tally_.key_published();
            tally_.key_emitted();
        }
    }
}

}
