// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "infra/narrow_duration.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "proto/build_generation.h"

namespace mister::app {

struct DiskLaneRoute {

    static constexpr bool kCountsBindRefusals = true;
    bool bound = false;
    proto::BuildGeneration bind_gen{};
    proto::BuildGeneration gone{};
    infra::Tally revoked{};
    infra::Tally bind_refusals{};
    infra::Tally requests{};
    infra::Tally repeats{};
    infra::Tally bad{};
    infra::Tally skips{};
    infra::Tally reads{};
    infra::Tally filler{};
    infra::Tally late_filler{};
    infra::Tally ahead_made{};
    infra::Tally ahead_hit{};
    infra::Tally writes{};
    infra::Tally creates{};
    infra::Tally discards{};
    infra::Tally write_fails{};
    infra::Tally dropped{};
    infra::Tally wrong_total{};
    infra::Tally withdrawn{};
    infra::Tally strays{};
    infra::Tally cut{};
    infra::Tally lost{};
    infra::Tally left_idle{};
    infra::Tally stuck{};
    infra::Micros32 wait_max{};
    infra::Micros32 hold_max{};
};

static_assert(std::is_trivially_copyable_v<DiskLaneRoute>);
using DiskLaneRouteCell = xthread::Telemetry<DiskLaneRoute, SeatTag::Io>;

}
