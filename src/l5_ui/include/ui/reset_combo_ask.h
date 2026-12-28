// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/input/raw_key_edge.h"
#include "proto/reset_edge.h"

namespace mister::ui {

[[nodiscard]] constexpr std::optional<proto::ResetEdge> reset_combo_edge(
    const app::input::RawKeyEdge& edge
) noexcept {
    if (!edge.pressed)
        return std::nullopt;
    switch (edge.intent) {
        case app::input::KeyIntent::ResetCombo:
            return proto::ResetEdge::kbd_combo(false);
        case app::input::KeyIntent::ColdResetCombo:
            return proto::ResetEdge::kbd_combo(true);
        case app::input::KeyIntent::Key:
        case app::input::KeyIntent::IniSwitch:
        case app::input::KeyIntent::KeepPicture:
        case app::input::KeyIntent::CancelPicture:
        case app::input::KeyIntent::HotkeyRepeat:
        case app::input::KeyIntent::CoreF11:
        case app::input::KeyIntent::MenuWithAlt:
        case app::input::KeyIntent::MenuWithWin:
            break;
    }
    return std::nullopt;
}

}
