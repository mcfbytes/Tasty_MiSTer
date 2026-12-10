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

[[nodiscard]] constexpr std::string_view status_pane_title(StatusPane pane) noexcept {
    switch (pane) {
        case StatusPane::NetworkStatus:
            return "Network status";
        case StatusPane::Drives:
            return "Drives";
        case StatusPane::System:
            return "System";
        case StatusPane::VideoOutput:
            return "Video output";
        case StatusPane::Sound:
            return "Sound";
        case StatusPane::IniProblems:
            return "INI problems";
        case StatusPane::LinkHealth:
            return "Link health";
        case StatusPane::MenuRenderer:
            return "Menu renderer";
        case StatusPane::kCount:
            break;
    }
    return "Status";
}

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
