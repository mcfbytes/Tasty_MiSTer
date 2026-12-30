// SPDX-License-Identifier: GPL-3.0-or-later
#include "pcm_wires.h"

namespace mister::fw {

PcmWires::PcmWires(Ground& g) noexcept
    : commands_{g.wakes.pcm_wake},
      feed_{g.wakes.pcm_wake},
      mailbox_{g.wakes.pcm_wake},
      companion_{g.wakes.pcm_wake} {}

}
