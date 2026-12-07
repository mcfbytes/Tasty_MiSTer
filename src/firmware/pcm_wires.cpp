// SPDX-License-Identifier: GPL-3.0-or-later
#include "pcm_wires.h"

namespace mister::fw {

PcmWires::PcmWires(const BootParts& plat, Ground& g) noexcept
    : commands_{g.wakes.pcm_wake},
      feeder_{g.clock, commands_, g.wakes.pcm_wake, infra::OptRef<const svc::Vfs>{plat.vfs}},
      mailbox_{g.wakes.pcm_wake} {}

}
