// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "infra/cell_gen.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "proto/build_generation.h"

namespace mister::app {

struct StageRoute {

    static constexpr bool kCountsBindRefusals = true;
    bool bound = false;
    proto::BuildGeneration bind_gen{};
    infra::Tally posts{};
    infra::Tally copies{};
    infra::Tally busy_polls{};
    infra::Tally failures{};
    infra::Tally revoked{};
    infra::Tally bind_refusals{};
};

static_assert(std::is_trivially_copyable_v<StageRoute>);
using StageRouteCell = xthread::Telemetry<StageRoute, SeatTag::Main>;

using StageLeaseCell = xthread::Telemetry<infra::CellGen, SeatTag::Main>;

}
