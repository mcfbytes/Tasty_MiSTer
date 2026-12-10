// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstdint>

#include "infra/seat.h"
#include "ui/types.h"

namespace mister::ui {

struct MenuLockKnobs {
    TASTY_SEAT_RESIDENT(Ui);
    static constexpr LockStepCount kMaxSteps{24};
    enum class Step : std::uint8_t { Up, Down, Left, Right, A, B };
    std::array<Step, kMaxSteps.v> steps{};
    LockStepCount count{};
    std::chrono::seconds unlocked_for{};

    [[nodiscard]] constexpr bool locked() const noexcept { return !count.empty(); }

    [[nodiscard]] constexpr Step owed(LockStepCount entered) const noexcept {
        return entered.slot_of(steps);
    }

    [[nodiscard]] constexpr bool add(Step s) noexcept {
        if (count >= kMaxSteps)
            return false;
        count.slot_of(steps) = s;
        count += LockStepCount{1};
        return true;
    }

    friend constexpr bool operator==(const MenuLockKnobs&, const MenuLockKnobs&) = default;
};

}
