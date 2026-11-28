// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/types.h"

namespace mister::hal {

struct FabricSpan {
    FabricAddr base{};
    FabricAddr end{};

    [[nodiscard]] constexpr bool empty() const noexcept { return !(base < end); }

    [[nodiscard]] constexpr bool contains(FabricAddr a) const noexcept {
        return !(a < base) && a < end;
    }

    friend constexpr bool operator==(FabricSpan, FabricSpan) = default;
};

}
