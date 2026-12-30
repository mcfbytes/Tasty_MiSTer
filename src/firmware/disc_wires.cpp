// SPDX-License-Identifier: GPL-3.0-or-later
#include "disc_wires.h"

namespace mister::fw {

DiscWires::DiscWires(Ground& ground) noexcept
    : prefetch_{ground.wakes.prefetch_wake},
      save_stage_orders_{ground.wakes.io_wake},
      slot_doors_{
          ground.wakes.io_wake,
          infra::OptRef<xthread::WakeFlag>{ground.wakes.disk_activity}
      },
      storage_{ground.wakes.io_wake, infra::OptRef<const proto::SlotFloors>{slot_doors_.floors()}} {
}

}
