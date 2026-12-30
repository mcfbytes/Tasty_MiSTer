// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"
#include "main_cx.h"
#include "open_verdict.h"
#include "svc/config_snapshot.h"

namespace mister::fw {

enum class HdSeat : std::uint8_t { Absent, Bound };

struct LatchedMains;

class LatchedSeats {
    TASTY_SEAT_EXEMPT(boot);

public:
    LatchedSeats() = default;
    LatchedSeats(const LatchedSeats&) = delete;
    LatchedSeats& operator=(const LatchedSeats&) = delete;
    virtual ~LatchedSeats() = default;

    virtual void open(OpenVerdict& verdict) noexcept = 0;
    [[nodiscard]] virtual HdSeat hd_seat() const noexcept = 0;

    virtual void choose_launcher(bool chosen) noexcept = 0;

    virtual void latch(const svc::ConfigSnapshot& boot, OpenVerdict& verdict) noexcept = 0;

    [[nodiscard]] virtual LatchedMains mains(const MainCx& cx) noexcept = 0;
};

}
