// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>

#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"

namespace mister::app {

struct LaneWindowFigures {
    TASTY_SEAT_EXEMPT(const_shared);
    proto::FileSize sent{};
    infra::Tally room_waits{};
    std::chrono::microseconds waited{};
    friend bool operator==(const LaneWindowFigures&, const LaneWindowFigures&) = default;
};

}
