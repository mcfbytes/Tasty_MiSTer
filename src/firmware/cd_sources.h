// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/disk_relay.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/xthread/counter.h"

namespace mister::fw {

struct CdSources {
    infra::OptRef<const xthread::Counter> polls{};
    infra::OptRef<const xthread::Counter> lent{};
    infra::OptRef<const app::DriveTallyCell> drive{};
};

}
