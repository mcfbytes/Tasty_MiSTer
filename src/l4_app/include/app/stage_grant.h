// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/block_grant.h"
#include "hal/reg_lend.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/link/staging_extent.h"

namespace mister::app {

struct StageGrantBody {
    hal::reg::Lend done{};
    proto::link::StagingExtent extent{};

    [[nodiscard]] bool live() const noexcept { return done.lent() && !extent.size.empty(); }
};

struct StageGrant : BlockGrant<StageGrantBody> {};

static_assert(BlockGrantRecord<StageGrant>);
using StageGrantCell = xthread::Telemetry<StageGrant, SeatTag::Main>;

}
