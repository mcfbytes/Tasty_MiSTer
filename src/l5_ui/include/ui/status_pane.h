// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/clock.h"

namespace mister::ui {

enum class StatusPane : std::uint8_t {
    NetworkStatus,
    Drives,
    System,
    VideoOutput,
    Sound,
    IniProblems,
    LinkHealth,
    MenuRenderer,
    kCount,
};

[[nodiscard]] std::string status_span_text(std::chrono::seconds span);

class StatusWait {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr std::chrono::seconds kGrace{1};
    static constexpr std::string_view kChecking = "Checking...";
    static constexpr std::string_view kUnavailable = "Not available";

    explicit StatusWait(infra::OptRef<const os::IClock> clock) noexcept
        : clock_(clock),
          opened_(clock.has_value() ? clock->now() : os::RawMonotonicClock::time_point{}) {}

    [[nodiscard]] std::string_view word(bool may_arrive) const noexcept {
        if (may_arrive && clock_.has_value() && clock_->now() - opened_ < kGrace)
            return kChecking;
        return kUnavailable;
    }

private:
    infra::OptRef<const os::IClock> clock_{};
    os::RawMonotonicClock::time_point opened_{};
};

}
