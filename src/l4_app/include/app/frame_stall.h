// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "infra/seat.h"
#include "os/clock.h"
#include "os/raw_monotonic_clock.h"

namespace mister::app {

class FrameStall {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr std::chrono::milliseconds kBound{20};

    [[nodiscard]] bool look(bool busy, const os::IClock& clock) noexcept;

    [[nodiscard]] bool stalled() const noexcept { return stalled_; }

private:
    std::optional<os::RawMonotonicClock::time_point> since_{};
    bool stalled_ = false;
};

}
