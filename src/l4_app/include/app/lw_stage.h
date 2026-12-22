// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/lw_grant_stamp.h"
#include "app/stage_grant.h"
#include "hal/reg_lend.h"
#include "infra/seat.h"
#include "proto/link/staging_extent.h"

namespace mister::app {

struct LwStage {
    TASTY_SEAT_RESIDENT(Main);
    using Grant = StageGrant;
    hal::reg::Lend doorbell{};
    hal::reg::Lend done{};
    proto::link::StagingExtent extent{};
    LwGrantStamp stamp{};

    [[nodiscard]] Grant lend() const noexcept {
        return Grant{
            {.block = doorbell, .gen = stamp.gen(), .body = {.done = done, .extent = extent}}
        };
    }
};

}
