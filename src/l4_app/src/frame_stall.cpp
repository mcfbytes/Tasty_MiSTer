// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/frame_stall.h"

#include <utility>

namespace mister::app {

bool FrameStall::look(bool busy, const os::IClock& clock) noexcept {
    TASTY_SEAT_BODY(FrameStall);
    if (!busy) {
        since_.reset();
        return std::exchange(stalled_, false);
    }
    const os::RawMonotonicClock::time_point now = clock.now();
    if (!since_)
        since_ = now;
    if (stalled_ || now - *since_ < kBound)
        return false;
    stalled_ = true;
    return true;
}

}
