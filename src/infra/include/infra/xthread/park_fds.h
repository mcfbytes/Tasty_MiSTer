// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <expected>

#include "infra/error.h"
#include "infra/seat.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/wake_flag.h"

namespace mister::infra::xthread {

template <SeatTag Seat>
class SeatParkFds {
    TASTY_SEAT_EXEMPT(component);

public:
    [[nodiscard]] static Ex<SeatParkFds<SeatTag::Unbound>> create(
        WakeFlag& wake,
        WakeFlag& stop
    ) noexcept {
        return open_<SeatTag::Unbound>(wake, stop);
    }

    template <SeatTag S>
    [[nodiscard]] static Ex<SeatParkFds<S>> create(WakeRef<S> wake, WakeFlag& stop) noexcept {
        return open_<S>(wake.flag(), stop);
    }

    template <SeatTag S>
    [[nodiscard]] static Ex<SeatParkFds<S>> create(ParkWake<S>& wake, WakeFlag& stop) noexcept {
        return open_<S>(wake.flag(), stop);
    }

    template <SeatTag From>
        requires(From == SeatTag::Unbound && Seat != SeatTag::Unbound)
    SeatParkFds(SeatParkFds<From>&& o) noexcept : wake_(o.wake_),
                                                  stop_(o.stop_) {}

    SeatParkFds(SeatParkFds&&) noexcept = default;
    SeatParkFds(const SeatParkFds&) = delete;
    SeatParkFds& operator=(const SeatParkFds&) = delete;
    SeatParkFds& operator=(SeatParkFds&&) = delete;

    [[nodiscard]] WakeFlag& wake() const noexcept { return *wake_; }

    [[nodiscard]] WakeFlag& stop() const noexcept { return *stop_; }

    [[nodiscard]] int stop_fd() const noexcept { return stop_->fd(); }

private:
    template <SeatTag>
    friend class SeatParkFds;

    SeatParkFds(WakeFlag& wake, WakeFlag& stop) noexcept : wake_(&wake), stop_(&stop) {}

    template <SeatTag S>
    [[nodiscard]] static Ex<SeatParkFds<S>> open_(WakeFlag& wake, WakeFlag& stop) noexcept {
        if (wake.fd() < 0) {
            if (auto r = wake.open_fd(); !r)
                return std::unexpected(r.error());
        }
        if (stop.fd() < 0) {
            if (auto r = stop.open_fd(); !r)
                return std::unexpected(r.error());
        }
        return SeatParkFds<S>{wake, stop};
    }

    WakeFlag* wake_;
    WakeFlag* stop_;
};

using ParkFds = SeatParkFds<SeatTag::Unbound>;

}
