// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/disk_lane_grant.h"
#include "app/lw_grant_stamp.h"
#include "hal/ocram.h"
#include "infra/seat.h"

namespace mister::app {

struct OcramDisk {
    TASTY_SEAT_EXEMPT(component);
    using Grant = DiskLaneGrant;
    hal::ocram::RingLend ring{};
    LwGrantStamp stamp{};

    [[nodiscard]] Grant lend() const noexcept {
        return Grant{{.block = {}, .gen = stamp.gen(), .body = {.ring = ring}}};
    }
};

}
