// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/role_fold.h"

#include <optional>

#include "input_rules.h"
#include "svc/input/device_role.h"
#include "svc/input/input_device.h"
#include "svc/input/jamma_panel.h"

namespace mister::svc::input {

namespace {

[[nodiscard]] std::optional<PlayerIndex> emu_player(KbdEmu mode) noexcept {
    switch (mode) {
        case KbdEmu::Joy0:
            return kPlayers[0];
        case KbdEmu::Joy1:
            return kPlayers[1];
        case KbdEmu::Off:
        case KbdEmu::Mouse:
            break;
    }
    return std::nullopt;
}

}

bool fold_roles(const InputDevice& d, KbdEmu mode, PlayerMasks& masks) noexcept {
    const RoleKind kind = d.engines().role.kind;

    if (const std::optional<JammaPanel> panel = JammaPanel::of(d.engines().role)) {
        for (const JammaPanel::Share& side : panel->shares(d.core_keys())) {
            JoyMask& mask = masks[side.player];
            mask = mask.with(rules::mask_for(d.joy_map(), side.buttons));
        }
        return true;
    }
    if (kind != RoleKind::None)
        return false;
    if (const std::optional<PlayerIndex> player = emu_player(mode)) {
        const JoyMask typed = rules::mask_for(d.joy_map(), d.core_keys().only(kKeyboardKeys));
        masks[*player] = masks[*player].with(typed);
    }
    return false;
}

bool role_reads_keys(const InputDevice& d, KbdEmu mode) noexcept {
    const RoleKind kind = d.engines().role.kind;
    if (JammaPanel::of(d.engines().role))
        return true;
    return kind == RoleKind::None && emu_player(mode).has_value();
}

bool role_takes_key(const InputDevice& d, EvdevCode code) noexcept {
    return d.engines().role.kind == RoleKind::KeyboardJoystick && code.is_key();
}

}
