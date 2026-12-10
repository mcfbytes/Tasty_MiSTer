// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/input/axis_level.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"

namespace mister::app::hd {

struct AxisBar {
    FixedStr<12, StrFit::Clip> name{};
    input::AxisLevel level{};
    friend bool operator==(const AxisBar&, const AxisBar&) = default;
};

}
