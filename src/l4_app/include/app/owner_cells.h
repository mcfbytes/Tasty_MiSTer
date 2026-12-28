// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/bay_counts.h"
#include "app/config_slot_cell.h"
#include "app/core_ini.h"
#include "app/core_notice.h"
#include "app/game_id.h"
#include "app/owner_crossings.h"
#include "app/save_director_status.h"
#include "app/script_output.h"
#include "app/stage_grant.h"
#include "app/stage_route.h"
#include "app/ui_request_ring.h"
#include "app/window_tally.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_role.h"
#include "infra/xthread/park_wake.h"

namespace mister::app {

struct OwnerCells {
    TASTY_SEAT_EXEMPT(boot);

    explicit OwnerCells(xthread::WakeRef<SeatTag::Main> main_wake) noexcept
        : ui_requests(main_wake) {}

    OwnerCells(const OwnerCells&) = delete;
    OwnerCells& operator=(const OwnerCells&) = delete;

    UiRequestRing ui_requests;
    OwnerCrossings counts{};
    WindowTally::Cell windows{};
    BayCountsCell bay_counts{};

    StageGrantCell stage_grant{};
    StageLeaseCell stage_lease{};
    StageRouteCell stage_route{};
    SaveDirectorCell save_director{};
    CoreNoticeCell core_notice{};
    GameIdCell game_id{};
    CoreIni::Cells ini{};
    ConfigSlotCell config_slot{};
    ScriptOutputCell script_output{};
};

}
