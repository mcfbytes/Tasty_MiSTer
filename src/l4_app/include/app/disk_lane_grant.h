// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/block_grant.h"
#include "hal/ocram.h"
#include "infra/cell_gen.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

struct DiskLaneGrantBody {
    hal::ocram::RingLend ring{};

    [[nodiscard]] bool live() const noexcept {
        return ring.lent()
            && ring.desc().kind() == hal::ocram::RingDesc::Kind::Disk
            && ring.desc().ring() == hal::ocram::Ring::Sector;
    }
};

struct DiskLaneGrant : BlockGrant<DiskLaneGrantBody> {

    [[nodiscard]] bool live() const noexcept { return body.live(); }
};

static_assert(BlockGrantRecord<DiskLaneGrant>);
using DiskLaneGrantCell = xthread::Telemetry<DiskLaneGrant, SeatTag::Main>;

using DiskLaneLeaseCell = xthread::Telemetry<infra::CellGen, SeatTag::Io>;

}
