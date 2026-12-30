// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/lane_window_figures.h"
#include "app/load_window_counts.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

class WindowTally final {
    TASTY_SEAT_RESIDENT(Main);

public:
    using Cell = xthread::Telemetry<LoadWindowCounts, SeatTag::Main>;

    explicit WindowTally(Cell& cell) noexcept : cell_(cell) {}

    void refused(Errc why) noexcept {
        counts_.refusals.add();
        counts_.refusal = why;
    }

    void opened() noexcept { counts_.windows.add(); }

    void cancelled() noexcept { counts_.cancelled.add(); }

    void lane(const LaneWindowFigures& largest) noexcept {
        if (largest == counts_.lane)
            return;
        counts_.lane = largest;
        publish();
    }

    void publish() noexcept { cell_.publish(counts_); }

    [[nodiscard]] const LoadWindowCounts& counts() const noexcept { return counts_; }

private:
    LoadWindowCounts counts_{};
    Cell& cell_;
};

}
