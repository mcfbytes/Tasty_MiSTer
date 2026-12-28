// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/prelude_stats.h"
#include "app/video_geometry_record.h"
#include "app/video_pump_stats.h"
#include "infra/prelude.h"
#include "infra/seat_role.h"

namespace mister::app {

struct VideoPumpCells {
    TASTY_SEAT_EXEMPT(boot);
    VideoPumpCells() = default;
    VideoPumpCells(const VideoPumpCells&) = delete;
    VideoPumpCells& operator=(const VideoPumpCells&) = delete;

    VideoStatsCell stats{};
    VideoGeometryCell geometry{};
    PreludeStatsCell prelude{};
};

}
