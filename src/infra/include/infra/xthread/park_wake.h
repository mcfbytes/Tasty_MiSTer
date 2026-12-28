// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "infra/xthread/wake_flag.h"

namespace mister::infra::xthread {

template <SeatTag Seat>
class ParkWake {
    TASTY_SEAT_MEDIATOR(Any, Any);
    static_assert(
        Seat != SeatTag::Unbound && Seat != SeatTag::RT,
        "a park wake belongs to a named seat that parks"
    );

public:
    ParkWake() = default;
    ParkWake(const ParkWake&) = delete;
    ParkWake& operator=(const ParkWake&) = delete;
    ParkWake(ParkWake&&) = delete;
    ParkWake& operator=(ParkWake&&) = delete;

    [[nodiscard]] WakeFlag& flag() noexcept { return flag_; }

private:
    WakeFlag flag_{};
};

template <SeatTag Seat>
class WakeRef {
    TASTY_SEAT_EXEMPT(component);

public:
    WakeRef(ParkWake<Seat>& wake) noexcept : flag_(&wake.flag()) {}

    WakeRef(WakeFlag& flag) noexcept : flag_(&flag) {}

    [[nodiscard]] WakeFlag& flag() const noexcept { return *flag_; }

private:
    WakeFlag* flag_;
};

}
