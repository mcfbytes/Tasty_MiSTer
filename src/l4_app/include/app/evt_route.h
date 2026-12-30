// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "infra/cell_gen.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

struct EvtRoute {

    static constexpr bool kCountsBindRefusals = true;
    bool bound = false;
    infra::Tally revoked{};
    infra::Tally bind_refusals{};
    infra::Tally skipped{};
};

static_assert(std::is_trivially_copyable_v<EvtRoute>);
using EvtRouteCell = xthread::Telemetry<EvtRoute, SeatTag::Io>;
using EvtLeaseCell = xthread::Telemetry<infra::CellGen, SeatTag::Io>;

}
