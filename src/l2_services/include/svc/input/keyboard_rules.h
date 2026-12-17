// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "svc/input/vid_pid_key.h"
#include "svc/types.h"

namespace mister::svc {
class ConfigSnapshot;
}

namespace mister::svc::input {

enum class ResetCombo : std::uint8_t { CtrlAltRightAlt, CtrlWinRightWin, CtrlAltDel, KeyrahFirst };

struct KeyboardRules {
    std::optional<VidPidKey> keyrah{};
    bool menu_as_rgui = false;
    ResetCombo reset_combo = ResetCombo::CtrlAltRightAlt;
    std::optional<EvdevCode> xbe2_shift{};
    friend constexpr bool operator==(const KeyboardRules&, const KeyboardRules&) = default;
};

[[nodiscard]] KeyboardRules parse_keyboard_rules(const ConfigSnapshot& cfg) noexcept;

}
