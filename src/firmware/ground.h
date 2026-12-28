// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/xthread/wake_flag.h"
#include "open_verdict.h"
#include "os/monotonic_clock.h"
#include "seat_stops.h"
#include "seat_wakes.h"

namespace mister::fw {

struct Ground {
    TASTY_SEAT_EXEMPT(boot);

    explicit Ground(xthread::WakeFlag& rt_wake) noexcept : stops(rt_wake) {}

    OpenVerdict verdict{};
    os::MonotonicClock clock;
    SeatWakes wakes;
    SeatStops stops;
};

}
