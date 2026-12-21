// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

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

    void refused(Errc why) noexcept {
        counts_.refusals.add();
        counts_.refusal = why;
    }

    void opened() noexcept { counts_.windows.add(); }

    void cancelled() noexcept { counts_.cancelled.add(); }

    void publish() noexcept { cell_.publish(counts_); }

    [[nodiscard]] const LoadWindowCounts& counts() const noexcept { return counts_; }

    [[nodiscard]] const Cell& cell() const noexcept { return cell_; }

private:
    LoadWindowCounts counts_{};
    Cell cell_{};
};

}
