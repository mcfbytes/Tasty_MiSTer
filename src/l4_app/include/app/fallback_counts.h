// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::app {

struct FallbackCounts {
    TASTY_SEAT_EXEMPT(const_shared);
    infra::Tally start_timeouts{};
    infra::Tally front_end_asked{};
    infra::Tally front_end_failed{};
};

}
