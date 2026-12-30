// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/lane_window_figures.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::app {

struct LoadWindowCounts {
    TASTY_SEAT_EXEMPT(const_shared);
    infra::Tally windows{};
    infra::Tally refusals{};
    std::optional<Errc> refusal{};
    infra::Tally cancelled{};
    LaneWindowFigures lane{};
};

}
