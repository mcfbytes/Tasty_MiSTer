// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

struct DoorbellStats {
    infra::Tally declared{};
    infra::Tally bound{};
    infra::Tally refusals{};
    infra::Tally fallbacks{};
    infra::Tally retirements{};
    infra::Tally release_failures{};

    friend constexpr bool operator==(const DoorbellStats&, const DoorbellStats&) = default;
};

static_assert(std::is_trivially_copyable_v<DoorbellStats>);

using DoorbellStatsCell = xthread::Telemetry<DoorbellStats, SeatTag::Main>;

}
