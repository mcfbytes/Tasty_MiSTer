// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MISTER_APP_IDLE_BLANK_H
#define MISTER_APP_IDLE_BLANK_H

#include <chrono>
#include <cstdint>
#include <optional>
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/deadline.h"
#include "os/raw_monotonic_clock.h"

namespace mister::app {

class IdleBlank {
    TASTY_SEAT_RESIDENT(Ui);

public:
    void set_timeout_minutes(std::chrono::minutes m) noexcept;

    std::optional<bool> tick(
        os::RawMonotonicClock::time_point now,
        std::uint32_t activity,
        bool grabbed
    ) noexcept;

    bool blanked() const noexcept { return blanked_; }

    bool enabled() const noexcept { return minutes_ != std::chrono::minutes{}; }

    infra::Tally blanks() const noexcept { return blanks_; }

    infra::Tally wakes() const noexcept { return wakes_; }

private:
    os::Deadline deadline_{os::Deadline::immediate()};
    infra::Tally last_activity_{};
    infra::Tally blanks_{};
    infra::Tally wakes_{};
    std::chrono::minutes minutes_{};
    bool armed_ = false;
    bool blanked_ = false;
    bool seen_ = false;
};

}

#endif
