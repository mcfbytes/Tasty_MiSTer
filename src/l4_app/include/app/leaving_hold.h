// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "proto/autosave_policy.h"

namespace mister::app {

class LeavingHold {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr std::chrono::nanoseconds kBound = std::chrono::seconds{2};
    static_assert(kBound < proto::kRebootCommitBound, "a reboot's own drain outlasts the hold");

    void begin(const os::IClock& clock) noexcept {
        TASTY_SEAT_BODY(LeavingHold);
        due_ = os::Deadline::in(clock, kBound);
    }

    [[nodiscard]] bool settle(bool owed, const os::IClock& clock) noexcept {
        TASTY_SEAT_BODY(LeavingHold);
        if (!due_)
            return false;
        const bool expired = owed && due_->expired(clock);
        if (owed && !expired)
            return false;
        due_.reset();
        done_ = true;
        return expired;
    }

    [[nodiscard]] bool holding() const noexcept { return due_.has_value(); }

    [[nodiscard]] bool done() const noexcept { return done_; }

    void clear() noexcept {
        TASTY_SEAT_BODY(LeavingHold);
        due_.reset();
        done_ = false;
    }

private:
    std::optional<os::Deadline> due_{};
    bool done_ = false;
};

}
