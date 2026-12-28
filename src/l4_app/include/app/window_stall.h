// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "hal/ocram_types.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/raw_monotonic_clock.h"
#include "proto/types.h"

namespace mister::app {

class WindowStall {
    TASTY_SEAT_RESIDENT(Main);

public:
    static constexpr std::chrono::milliseconds kBound{2000};

    void waits(proto::ActKey window, hal::ocram::RingIndex tail, const os::IClock& clock) noexcept;

    void moved() noexcept;

    [[nodiscard]] bool stalled() const noexcept { return stalled_; }

private:
    struct Mark {
        proto::ActKey window{};
        hal::ocram::RingIndex tail{};
        os::RawMonotonicClock::time_point since{};
    };

    std::optional<Mark> mark_{};
    bool stalled_ = false;
};

}
