// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/doorbell_cell.h"
#include "app/fallback_counts.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_role.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

struct OwnerCrossings {
    TASTY_SEAT_EXEMPT(boot);
    OwnerCrossings() = default;
    OwnerCrossings(const OwnerCrossings&) = delete;
    OwnerCrossings& operator=(const OwnerCrossings&) = delete;

    xthread::Counter mgl_row0{};

    xthread::Counter save_write_failures{};

    xthread::Counter settings_write_failed{};

    xthread::Counter pause_expiries{};

    xthread::Counter recover_polls{};

    xthread::Telemetry<FallbackCounts, SeatTag::Main> fallbacks{};
    DoorbellStatsCell doorbell{};
};

}
