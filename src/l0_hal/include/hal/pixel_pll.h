// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/pixel_clock_mhz.h"
#include "hal/pixel_pll_plan.h"

namespace mister::hal {

class IPixelPll {
public:
    virtual ~IPixelPll() = default;

    [[nodiscard]] virtual std::optional<PixelPllPlan> plan(PixelClockMhz target) const noexcept = 0;

protected:
    IPixelPll() = default;
    IPixelPll(const IPixelPll&) = default;
    IPixelPll& operator=(const IPixelPll&) = default;
};

}
