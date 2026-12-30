// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "svc/input/stick_index.h"
#include "svc/types.h"

namespace mister::svc::input {

struct StickPlace {
    PlayerIndex player{};
    StickIndex stick{};
    friend constexpr bool operator==(StickPlace, StickPlace) = default;
};

}
