// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <utility>

#include "hal/fpga_memory.h"
#include "tasty_splash.h"

namespace mister::fw {

struct TastySplashTestAccess {

    static void adopt(TastySplash& s, const hal::ApertureRegion& fb, hal::FpgaMemory mem) noexcept {
        s.fb_region_ = fb;
        s.fb_.emplace(std::move(mem));
    }
};

}
