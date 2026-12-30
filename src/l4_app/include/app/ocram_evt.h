// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/evt_grant.h"
#include "app/lw_grant_stamp.h"
#include "hal/ocram.h"
#include "infra/seat.h"
#include "os/uio_handle.h"

namespace mister::app {

struct OcramEvt {
    TASTY_SEAT_RESIDENT(Main);
    using Grant = EvtGrant;
    hal::ocram::RingLend ring{};
    os::UioHandle line{};
    LwGrantStamp stamp{};

    [[nodiscard]] Grant lend() const noexcept {
        return Grant{
            {.block = {}, .gen = stamp.gen(), .body = {.ring = ring, .line = line.borrow()}}
        };
    }
};

}
