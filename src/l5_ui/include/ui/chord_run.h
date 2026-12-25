// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "app/input/captured_chord.h"
#include "app/types.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/raw_monotonic_clock.h"
#include "svc/types.h"

namespace mister::ui {

class ControllerPort;

class ChordRun {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::chrono::seconds kHold{5};

    explicit ChordRun(infra::OptRef<ControllerPort> port) noexcept : port_(port) {}

    ~ChordRun();
    ChordRun(const ChordRun&) = delete;
    ChordRun& operator=(const ChordRun&) = delete;

    [[nodiscard]] bool arm() noexcept;
    void disarm() noexcept;

    void poll(os::RawMonotonicClock::time_point now) noexcept;

    [[nodiscard]] const app::input::CapturedChord& side() const noexcept { return side_; }

    [[nodiscard]] bool is_only(svc::EvdevCode key) const noexcept;

    [[nodiscard]] svc::KeyHash device() const noexcept { return device_; }

    [[nodiscard]] svc::KeyHash touched() const noexcept { return touched_; }

    [[nodiscard]] app::input::ChordHold held_long(
        os::RawMonotonicClock::time_point now
    ) const noexcept;

private:
    infra::OptRef<ControllerPort> port_;
    std::optional<app::CaptureToken> token_{};
    app::input::CapturedChord side_{};
    svc::KeyHash device_{};
    svc::KeyHash touched_{};
    std::optional<os::RawMonotonicClock::time_point> since_{};
};

}
