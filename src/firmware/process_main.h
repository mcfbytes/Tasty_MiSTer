// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"
#include "infra/xthread/park_fds.h"
#include "os/epoll_set.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_set.h"
#include "infra/xthread/seat_main.h"
#include "infra/xthread/seat_park.h"
#include "infra/xthread/wake_flag.h"
#include "zone_follow.h"

namespace mister::app {
class SessionOwner;
}

namespace mister::fw {

struct SeatOutcomes;

inline constexpr infra::ParkTimeout kMainWakeMs{1000};

class ProcessMain final : public xthread::SeatMain<ProcessMain> {
    TASTY_SEAT_RESIDENT(Main);

public:
    ProcessMain(
        app::SessionOwner& owner,
        const SeatOutcomes& outcomes,
        xthread::SeatParkFds<SeatTag::Main> fds,
        infra::OptRef<const os::EpollSet> doorbells = {},
        infra::OptRef<ZoneFollow> zone = {}
    ) noexcept;
    ProcessMain(const ProcessMain&) = delete;
    ProcessMain& operator=(const ProcessMain&) = delete;
    ProcessMain(ProcessMain&&) = delete;
    ProcessMain& operator=(ProcessMain&&) = delete;

    static void pass(app::SessionOwner& owner) noexcept;

    void serve_pauses(infra::SeatSet live) noexcept;

    [[nodiscard]] bool launcher_chosen() const noexcept;

    void retire_lw_at_exit() noexcept;

    void start() noexcept;

    void serve() noexcept;
    [[nodiscard]] bool idle() const noexcept;
    [[nodiscard]] bool stopping() const noexcept;
    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept;

    [[nodiscard]] xthread::SeatPark& park() noexcept { return park_; }

    [[nodiscard]] bool paused() noexcept { return false; }

    [[nodiscard]] bool pause_pending() const noexcept { return false; }

    void settle() noexcept {}

private:
    app::SessionOwner& owner_;
    const SeatOutcomes& outcomes_;
    infra::OptRef<ZoneFollow> zone_;
    const xthread::WakeFlag& stop_;
    xthread::SeatPark park_;
};

static_assert(xthread::SeatBody<ProcessMain>);

}
