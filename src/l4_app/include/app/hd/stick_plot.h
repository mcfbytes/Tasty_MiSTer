// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/input/axis_level.h"

namespace mister::app::hd {

struct StickPlot {
    input::AxisLevel x{};
    input::AxisLevel y{};
    input::AxisLevel ring{};
    bool shown = false;
    friend constexpr bool operator==(StickPlot, StickPlot) = default;
};

}
