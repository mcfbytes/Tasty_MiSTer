// SPDX-License-Identifier: GPL-3.0-or-later
#include "disc_wires.h"

namespace mister::fw {

DiscWires::DiscWires(Ground& ground) noexcept
    : prefetch_{ground.wakes.prefetch_wake},
      save_stage_orders_{ground.wakes.io_wake},
      storage_{ground.wakes.io_wake} {}

}
