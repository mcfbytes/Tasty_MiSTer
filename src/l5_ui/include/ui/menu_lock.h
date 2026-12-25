// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/seat.h"
#include "os/clock.h"
#include "ui/menu_lock_knobs.h"
#include "ui/types.h"

namespace mister::ui {

class MenuLock {
    TASTY_SEAT_RESIDENT(Ui);

public:
    void set_knobs(MenuLockKnobs k, bool at_boot) noexcept;

    [[nodiscard]] bool locked(os::RawMonotonicClock::time_point now) noexcept;

    void note_open(os::RawMonotonicClock::time_point now) noexcept;

    [[nodiscard]] bool feed(UiButtonMask pressed, os::RawMonotonicClock::time_point now) noexcept;

    void lock_now() noexcept;

    [[nodiscard]] bool locks_only_by_hand() const noexcept {
        return knobs_.locked() && knobs_.unlocked_for == std::chrono::seconds{};
    }

    [[nodiscard]] LockStepCount progress() const noexcept { return matched_; }

    [[nodiscard]] LockStepCount length() const noexcept { return knobs_.count; }

private:
    void relock_() noexcept;

    MenuLockKnobs knobs_{};
    bool locked_ = false;
    LockStepCount matched_{};
    std::optional<os::RawMonotonicClock::time_point> unlocked_at_{};
};

}
