// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "svc/input/abs_value.h"

namespace mister::svc::input {

struct GunPoint {
    AbsValue x{};
    AbsValue y{};
    bool trigger = false;
    friend constexpr bool operator==(GunPoint, GunPoint) = default;
};

}
