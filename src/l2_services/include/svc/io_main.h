// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "infra/xthread/counter.h"
#include "infra/opt_ref.h"
#include "os/epoll_set.h"
#include "infra/xthread/park_fds.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/xthread/pause_latch.h"
#include "infra/seat.h"
#include "infra/xthread/seat_main.h"
#include "infra/xthread/seat_park.h"
#include "infra/xthread/wake_flag.h"
#include "svc/io_coworker.h"
#include "svc/io_pass.h"

namespace mister::svc {

inline constexpr infra::ParkTimeout kIoBlockForever = infra::kForever;
static_assert(kIoBlockForever < infra::kNoWait, "an idle FIFO-23 seat must not wake on a timer");

class IoMain final : public xthread::SeatMain<IoMain> {
    TASTY_SEAT_RESIDENT(Io);

public:
    IoMain(
        xthread::SeatParkFds<SeatTag::Io> fds,
        xthread::PauseLatch& pause,
        const os::EpollSet& doorbells,
        std::unique_ptr<IIoBody> body,
        infra::OptRef<IoPassCell> pass = {}
    ) noexcept;
    IoMain(const IoMain&) = delete;
    IoMain& operator=(const IoMain&) = delete;
    IoMain(IoMain&&) = delete;
    IoMain& operator=(IoMain&&) = delete;

    [[nodiscard]] xthread::WakeFlag& wake() noexcept { return wake_; }

    [[nodiscard]] const xthread::Counter& bulk_deferred() const noexcept { return bulk_deferred_; }

    void start() noexcept;

    void serve() noexcept;
    [[nodiscard]] bool idle() const noexcept;

    [[nodiscard]] bool stopping() const noexcept { return stop_.ever_requested(); }

    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept {
        return infra::sooner_of(kIoBlockForever, body_->poll_period());
    }

    [[nodiscard]] xthread::SeatPark& park() noexcept { return park_; }

    [[nodiscard]] bool paused() noexcept { return pause_.observe(pause_seen_, *this); }

    [[nodiscard]] bool pause_pending() const noexcept { return pause_.pending(); }

    void settle() noexcept;

    void on_pause() noexcept;
    void on_resume() noexcept;
    [[nodiscard]] bool quiescent() const noexcept;

    [[nodiscard]] xthread::PauseLatch& pause_latch() noexcept { return pause_; }

private:
    xthread::WakeFlag& wake_;
    xthread::PauseLatch& pause_;
    xthread::PauseLatch::Observer pause_seen_{};
    const xthread::WakeFlag& stop_;
    const std::unique_ptr<IIoBody> body_;
    xthread::Counter bulk_deferred_;
    infra::OptRef<IoPassCell> pass_cell_;
    IoPass pass_acc_{};
    IoPassCount bulk_run_{};
    xthread::SeatPark park_;
};

static_assert(xthread::SeatBody<IoMain>);

}
