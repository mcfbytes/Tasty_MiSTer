// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/window_stall.h"

namespace mister::app {

void WindowStall::waits(
    proto::ActKey window,
    hal::ocram::RingIndex tail,
    const os::IClock& clock
) noexcept {
    TASTY_SEAT_BODY(WindowStall);
    const os::RawMonotonicClock::time_point now = clock.now();
    if (!mark_ || mark_->window != window || mark_->tail != tail) {
        mark_ = Mark{.window = window, .tail = tail, .since = now};
        stalled_ = false;
        return;
    }
    stalled_ = now - mark_->since >= kBound;
}

void WindowStall::moved() noexcept {
    TASTY_SEAT_BODY(WindowStall);
    mark_.reset();
    stalled_ = false;
}

}
