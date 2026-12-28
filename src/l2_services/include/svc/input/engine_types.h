// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/enum_set.h"
#include "svc/input/autofire_rate_index.h"
#include "svc/input/held_fire.h"
#include "svc/input/input_notice.h"

namespace mister::svc::input {

enum class KbdEmu : std::uint8_t { Off, Mouse, Joy0, Joy1 };

enum class LockLed : std::uint8_t { Num, Caps, Scroll, kCount };
using LockLeds = infra::EnumSet<LockLed>;

struct SpinnerPrediv {
    std::uint8_t v = 0;
    friend constexpr bool operator==(SpinnerPrediv, SpinnerPrediv) = default;
};

}
