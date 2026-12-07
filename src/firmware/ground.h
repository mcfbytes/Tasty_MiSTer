// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "open_verdict.h"
#include "os/monotonic_clock.h"
#include "seat_wakes.h"

namespace mister::fw {

struct Ground {
    TASTY_SEAT_EXEMPT(boot);

    OpenVerdict verdict{};
    os::MonotonicClock clock;
    SeatWakes wakes;
};

}
