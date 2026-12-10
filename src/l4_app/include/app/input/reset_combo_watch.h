// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "app/input/raw_key_edge.h"
#include "infra/enum_set.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/key_layer.h"

namespace mister::svc::input {
class InputDevice;
}

namespace mister::app::input {

class ResetComboWatch {
    TASTY_SEAT_RESIDENT(Input);

public:
    enum class ChordKey : std::uint8_t {
        LeftCtrl,
        LeftShift,
        LeftAlt,
        LeftGui,
        RightCtrl,
        RightShift,
        RightAlt,
        RightGui,
        Delete,
        kCount,
    };
    using Chord = infra::EnumSet<ChordKey>;

    void set_rules(svc::input::KeyboardRules rules) noexcept { rules_ = rules; }

    [[nodiscard]] std::optional<RawKeyEdge> on_report(const svc::input::InputDevice& d) noexcept;

private:
    [[nodiscard]] static Chord chord_for(svc::input::ResetCombo combo, bool keyrah) noexcept;

    svc::input::KeyboardRules rules_{};
    Chord held_{};
    bool fired_ = false;
};

}
