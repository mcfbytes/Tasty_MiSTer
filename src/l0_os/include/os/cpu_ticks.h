// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/percent.h"
#include "infra/seat.h"
#include "os/host_types.h"

namespace mister::os {

struct CpuTicks {
    TASTY_SEAT_EXEMPT(component);
    CpuTickCount busy{};
    CpuTickCount total{};

    [[nodiscard]] constexpr CpuTicks since(CpuTicks earlier) const noexcept {
        if (busy < earlier.busy || total < earlier.total)
            return CpuTicks{};
        return CpuTicks{.busy = busy - earlier.busy, .total = total - earlier.total};
    }

    [[nodiscard]] constexpr bool counted() const noexcept { return total != CpuTickCount{}; }

    [[nodiscard]] constexpr infra::Percent load() const noexcept { return busy.share_of(total); }

    friend constexpr bool operator==(CpuTicks, CpuTicks) = default;
};

}
