// SPDX-License-Identifier: GPL-3.0-or-later
#include "recorder_wires.h"

namespace mister::fw {

RecorderWires::RecorderWires(Ground& g) noexcept
    : rec_control_{g.wakes.capture_wake, xthread::Polled{}},
      raw_frames_{g.wakes.encode_wake, xthread::Polled{}},
      sidecar_ring_{g.wakes.rec_write_wake},
      chunks_{g.wakes.rec_write_wake, xthread::Polled{}} {}

}
