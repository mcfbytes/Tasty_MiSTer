// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "infra/cell_gen.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "proto/build_generation.h"

namespace mister::app {

struct SysRoute {

    static constexpr bool kCountsBindRefusals = true;
    bool bound = false;
    infra::Tally drains{};
    infra::Tally snapshots{};
    infra::Tally retries{};
    infra::Tally torn{};
    infra::Tally spurious{};
    infra::Tally revoked{};
    infra::Tally bind_refusals{};
    std::uint32_t lat_max_us = 0;
    proto::BuildGeneration bind_gen{};
};

static_assert(std::is_trivially_copyable_v<SysRoute>);
using SysRouteCell = xthread::Telemetry<SysRoute, SeatTag::Io>;

using SysLeaseCell = xthread::Telemetry<infra::CellGen, SeatTag::Io>;

}
