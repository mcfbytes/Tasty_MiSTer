// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <poll.h>

#include <cerrno>
#include <chrono>
#include <concepts>
#include <cstdint>
#include <iterator>

#include "infra/error.h"
#include "infra/xthread/park_like.h"
#include "infra/park_timeout.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/wake_flag.h"

namespace mister::infra::xthread {

class SeatPark {
    TASTY_SEAT_EXEMPT(component);

public:
    SeatPark(WakeFlag& wake, const WakeFlag& stop, int extra = -1) noexcept
        : wake_(wake),
          stop_(stop),
          extra_(extra) {
        if (wake_.fd() < 0)
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "SeatPark over a flag with no fd");
        if (stop_.fd() < 0)
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "SeatPark over a stop with no fd");
    }

    SeatPark(const SeatPark&) = delete;
    SeatPark& operator=(const SeatPark&) = delete;
    SeatPark(SeatPark&&) = delete;
    SeatPark& operator=(SeatPark&&) = delete;

    void arm() noexcept { wake_.arm(); }

    void mute_extra(bool on) noexcept { extra_muted_ = on; }

    void mute_stop(bool on) noexcept { stop_muted_ = on; }

    void disarm() noexcept { wake_.disarm(); }

    void wait(infra::ParkTimeout timeout) noexcept {
        const int ms = timeout.count();
        waits_.add();
        extra_ready_ = false;
        const short extra_events = extra_muted_ ? short{0} : short{POLLIN};
        const short stop_events = stop_muted_ ? short{0} : short{POLLIN};
        pollfd fds[3] =
            {{wake_.fd(), POLLIN, 0}, {stop_.fd(), stop_events, 0}, {extra_, extra_events, 0}};
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        int left = ms;
        int n = 0;
        for (;;) {
            n = ::poll(fds, static_cast<nfds_t>(std::size(fds)), left);
            if (n >= 0 || errno != EINTR)
                break;
            if (ms > 0)
                left = remaining_ms_(deadline, timeout);
        }
        if (n == 0) {
            timeouts_.add();
            return;
        }
        if (n < 0)
            fatal(infra::errno_error(Errc::os, ERR_SITE(), errno), "SeatPark poll");
        for (const pollfd& f : fds)
            if ((f.revents & POLLNVAL) != 0)
                fatal(Error{Errc::contract, ERR_SITE(), 0}, "SeatPark polls a closed fd");
        extra_ready_ = n > 0 && (fds[kExtraSlot].revents & POLLIN) != 0;
        if (n > 0 && (fds[0].revents & POLLIN) != 0) {
            wakes_.add();
            wake_.drain();
        }
    }

    [[nodiscard]] infra::Tally waits() const noexcept { return waits_; }

    [[nodiscard]] infra::Tally wakes() const noexcept { return wakes_; }

    [[nodiscard]] infra::Tally timeouts() const noexcept { return timeouts_; }

    [[nodiscard]] bool extra_ready() const noexcept { return extra_ready_; }

private:
    static constexpr std::size_t kExtraSlot = 2;

    static int remaining_ms_(
        std::chrono::steady_clock::time_point deadline,
        infra::ParkTimeout ceiling
    ) noexcept {
        return infra::park_timeout_for(deadline - std::chrono::steady_clock::now(), ceiling)
            .count();
    }

    WakeFlag& wake_;
    const WakeFlag& stop_;
    int extra_;
    infra::Tally waits_{};
    infra::Tally wakes_{};
    infra::Tally timeouts_{};
    bool extra_ready_ = false;
    bool extra_muted_ = false;
    bool stop_muted_ = false;
};

static_assert(ParkLike<SeatPark>);

}
