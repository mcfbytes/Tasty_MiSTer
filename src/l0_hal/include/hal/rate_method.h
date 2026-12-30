// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::hal {

enum class RateMethod : std::uint8_t { Auto, Clock, Genlock };

enum class RateWay : std::uint8_t { None, Clock, Genlock };

enum class RateRefusal : std::uint8_t {
    None,
    VrrOn,
    Mode,
    FrontPorch,
    CoreRate,
    NoClockChip,
    Unknown
};

struct RateFacts {
    bool offered = false;
    bool asked = false;
    RateWay way = RateWay::None;
    bool locked = false;
    RateRefusal why = RateRefusal::None;
    friend constexpr bool operator==(const RateFacts&, const RateFacts&) = default;
};

using RateFactsCell = xthread::Telemetry<RateFacts, SeatTag::Main>;

}
