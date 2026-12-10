// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/hd/step_number.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"

namespace mister::app::hd {

using StepLabel = FixedStr<16, StrFit::Clip>;

struct StepCount {
    StepNumber at{};
    StepNumber of{};

    [[nodiscard]] constexpr bool shown() const noexcept { return of != StepNumber{}; }

    [[nodiscard]] constexpr StepLabel label() const noexcept {
        StepLabel out{};
        if (!shown())
            return out;
        (void)out.assign("Step ");
        (void)out.append(at.text().view());
        (void)out.append(" of ");
        (void)out.append(of.text().view());
        return out;
    }

    friend constexpr bool operator==(StepCount, StepCount) = default;
};

}
