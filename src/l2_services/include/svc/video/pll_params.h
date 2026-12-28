// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "hal/pll_block.h"
#include "svc/video/pll_payload.h"

namespace mister::svc::video {

using hal::pll_reg_of;
using hal::pll_reg_word;
using hal::PllReg;

using hal::kPllZeroFraction;

inline constexpr double kFvcoFloorMhz = 400.0;
inline constexpr double kFvcoStepMhz = 50.0;
inline constexpr double kFvcoMaxMhz = 1500.0;
inline constexpr double kFractionScale = 4294967296.0;

struct PllParams {
    std::uint32_t c = 0;
    std::uint32_t m = 0;
    std::uint32_t k = 0;
    bool approximated = false;
};

}
