// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

struct MglPumpStats {
    infra::Tally routed{};
    infra::Tally superseded{};
    infra::Tally read_failures{};
    infra::Tally no_rbf{};
    infra::Tally loads{};
    infra::Tally load_retries{};
    infra::Tally armed{};
    infra::Tally abandoned{};
    infra::Tally arm_timeouts{};

    infra::Tally file_items{};
    infra::Tally publishes{};

    infra::Tally item_drops{};

    infra::Tally homes_unbound{};

    infra::Tally busy_replays{};

    infra::Tally paths_remembered{};
    infra::Tally remember_failures{};
};

using MglPumpCell = xthread::Telemetry<MglPumpStats, SeatTag::Ui>;

}
