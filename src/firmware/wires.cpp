// SPDX-License-Identifier: GPL-3.0-or-later
#include "wires.h"

#include <utility>

#include "infra/xthread/pause_latches.h"

namespace mister::fw {

Wires::Wires(const BootParts& plat, Ground& ground, std::unique_ptr<ModeWires> mode_slice) noexcept
    : pauses(
          xthread::PauseLatches::Wakes{
              .ui = ground.wakes.ui_wake,
              .input = ground.wakes.input_wake,
              .io = ground.wakes.io_wake,
              .nic = ground.wakes.nic_wake,
              .pcm = ground.wakes.pcm_wake,
              .prefetch = ground.wakes.prefetch_wake,
              .launcher = ground.wakes.launcher_wake,
              .asker = ground.wakes.main_wake
          }
      ),
      device{plat, ground},
      input{plat},
      disc{ground},
      nic{ground},
      capture{},
      surface{plat.link},
      pcm{plat, ground},
      replay{},
      rec{ground},
      zone_kick{ground.wakes.main_wake.kicker()},
      mode{std::move(mode_slice)} {}

}
