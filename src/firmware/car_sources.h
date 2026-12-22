// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/stage_route.h"
#include "disk_act_counters.h"
#include "infra/opt_ref.h"

namespace mister::fw {

struct CarSources {
    DiskActCounters floppy{};
    DiskActCounters ide{};
    infra::OptRef<const app::StageRouteCell> stage{};
};

}
