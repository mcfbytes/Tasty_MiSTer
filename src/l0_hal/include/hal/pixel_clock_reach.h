// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::hal {

enum class PixelClockReach : std::uint8_t { FixedAtRow, FollowsMode };

using PixelClockReachCell = xthread::Telemetry<PixelClockReach, SeatTag::Main>;

}
