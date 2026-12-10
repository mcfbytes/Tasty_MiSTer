// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "os/host_types.h"

namespace mister::os {

struct DiskSpace {
    TASTY_SEAT_EXEMPT(component);
    ByteSize total{};
    ByteSize free{};
    friend constexpr bool operator==(DiskSpace, DiskSpace) = default;
};

}
