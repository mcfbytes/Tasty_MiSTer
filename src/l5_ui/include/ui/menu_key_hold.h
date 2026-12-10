// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "infra/seat.h"
#include "os/clock.h"
#include "proto/types.h"

namespace mister::ui {

class MenuKeyHold {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Time = os::RawMonotonicClock::time_point;

    [[nodiscard]] bool on_code(proto::KeyCode code, Time now) noexcept;

    [[nodiscard]] bool fire(Time now, std::chrono::milliseconds hold) noexcept;

    [[nodiscard]] std::optional<Time> due(std::chrono::milliseconds hold) const noexcept;

    void reset() noexcept;

private:
    std::optional<Time> down_at_{};
    bool fired_ = false;
};

}
