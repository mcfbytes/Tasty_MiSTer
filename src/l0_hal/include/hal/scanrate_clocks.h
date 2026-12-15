// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/pixel_clock_mhz.h"

namespace mister::hal {

struct ScanrateClocks {
    PixelClockMhz table;
    PixelClockMhz exact;
};

}
