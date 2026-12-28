// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/input/pad_egress.h"
#include "infra/park_timeout.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/wake_flag.h"
#include "svc/input/dial_gate.h"
#include "svc/input/input_service.h"
#include "svc/input_gates.h"

namespace mister::app::input {

class DialEmitter {
    TASTY_SEAT_RESIDENT(Input);

public:
    static constexpr infra::ParkTimeout kSpinRetry{1};

    DialEmitter(
        const xthread::WakeFlag& edge_reset,
        xthread::Counter& activity,
        svc::input::InputService& svc,
        PadEgress& pads
    ) noexcept
        : edge_reset_(edge_reset),
          activity_(activity),
          svc_(svc),
          pads_(pads) {}

    DialEmitter(const DialEmitter&) = delete;
    DialEmitter& operator=(const DialEmitter&) = delete;

    void publish(bool muted, svc::InputGates gates) noexcept;

    [[nodiscard]] bool spin_owed() const noexcept { return gate_.spin_owed(); }

    [[nodiscard]] const svc::input::DialGate::Counts& counts() const noexcept {
        return gate_.counts();
    }

private:
    const xthread::WakeFlag& edge_reset_;
    xthread::Counter& activity_;
    svc::input::InputService& svc_;
    PadEgress& pads_;
    svc::input::DialGate gate_{};
    xthread::WakeFlag::Cursor reset_seen_{};
    infra::Tally binds_seen_{};
    infra::Tally gate_ends_seen_{};
};

}
