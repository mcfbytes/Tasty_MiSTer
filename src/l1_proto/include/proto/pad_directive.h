// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::proto {

enum class JoyTranslation : std::uint8_t {
    None = 0,
    DpadAsStick = 1,
    Neither = 2,
};

struct PadDirective {
    JoyTranslation translation = JoyTranslation::None;
    bool keyboard_first = false;
    friend constexpr bool operator==(const PadDirective&, const PadDirective&) = default;
};

}
