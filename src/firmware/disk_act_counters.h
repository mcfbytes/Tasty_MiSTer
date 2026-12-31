// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/xthread/counter.h"

namespace mister::fw {

struct DiskActCounters {
    infra::OptRef<const xthread::Counter> acts{};
    infra::OptRef<const xthread::Counter> lane{};
    infra::OptRef<const xthread::Counter> write_us{};
    infra::OptRef<const xthread::Counter> play_us{};
};

}
