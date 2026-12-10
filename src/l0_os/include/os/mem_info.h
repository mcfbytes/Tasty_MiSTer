// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "os/host_types.h"

namespace mister::os {

struct MemInfo {
    TASTY_SEAT_EXEMPT(component);
    ByteSize total{};
    ByteSize available{};
    friend constexpr bool operator==(MemInfo, MemInfo) = default;
};

}
