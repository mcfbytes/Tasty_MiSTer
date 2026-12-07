// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/replay/replay_control.h"
#include "app/replay/replay_ring.h"
#include "app/replay_status.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::fw {

struct ReplayWires {
    TASTY_SEAT_EXEMPT(boot);

    app::replay::ReplayRing replay_ring_{};
    app::replay::ReplayControlCell replay_control_{};
    app::ReplayStatusCell replay_status_{};
};

}
