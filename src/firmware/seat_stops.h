// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "hal/thread_map.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/wake_flag.h"

namespace mister::fw {

class SeatStops {
    TASTY_SEAT_EXEMPT(boot);

public:
    explicit SeatStops(xthread::WakeFlag& rt_wake) noexcept : rt_wake_(rt_wake) {}

    SeatStops(const SeatStops&) = delete;
    SeatStops& operator=(const SeatStops&) = delete;

    [[nodiscard]] xthread::WakeFlag& of(SeatTag s) noexcept {
        return s == SeatTag::RT ? rt_wake_ : flags_[hal::row_index(s)];
    }

    template <SeatTag S>
    [[nodiscard]] Ex<xthread::SeatParkFds<S>> open(xthread::WakeRef<S> wake) noexcept {
        static_assert(
            S != SeatTag::RT && S != SeatTag::Main,
            "these two park on no stop from here"
        );
        return xthread::ParkFds::create(wake, of(S));
    }

    template <SeatTag S>
    [[nodiscard]] Ex<xthread::SeatParkFds<S>> open(xthread::ParkWake<S>& wake) noexcept {
        return open(xthread::WakeRef<S>{wake});
    }

private:
    xthread::WakeFlag& rt_wake_;
    std::array<xthread::WakeFlag, hal::kThreadSeats> flags_{};
};

}
