// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/pixel_clock_mhz.h"
#include "hal/pll_block.h"

namespace mister::hal {

struct PixelPllPlan {
    PllBlock block;
    PixelClockMhz achieved;
    bool approximated = false;
};

}
