// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "infra/cell_gen.h"
#include "infra/tally.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

struct OsdRoute {

    static constexpr bool kCountsBindRefusals = false;
    bool bound = false;
    bool on_ocram = false;
    infra::Tally ring_lost = {};
    infra::Tally unbound_holds = {};
    infra::Tally full_holds = {};
    infra::Tally frames{};
    infra::Tally rows{};
    infra::Tally revoked{};
    infra::Tally restores{};
};

static_assert(std::is_trivially_copyable_v<OsdRoute>);
using OsdRouteCell = xthread::Telemetry<OsdRoute, SeatTag::Ui>;

using OsdLeaseCell = xthread::Telemetry<infra::CellGen, SeatTag::Ui>;

}
