// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"

namespace mister::os {

enum class TimeSource : std::uint8_t { NotSet, ClockChip, Network };

struct TimeFacts {
    TASTY_SEAT_EXEMPT(component);
    TimeSource source = TimeSource::NotSet;
    bool zone_set = false;
    bool clock_chip = false;
    bool time_service = false;
    friend constexpr bool operator==(TimeFacts, TimeFacts) = default;
};

}
