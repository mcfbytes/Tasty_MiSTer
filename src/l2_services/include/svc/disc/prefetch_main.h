// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/error.h"
#include "infra/xthread/park_fds.h"
#include "infra/park_timeout.h"
#include "infra/xthread/pause_latch.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/seat_main.h"
#include "infra/xthread/seat_park.h"
#include "infra/xthread/wake_flag.h"
#include "svc/disc/prefetch_wires.h"
#include "svc/disc/prefetch_worker.h"

namespace mister::svc::disc {

class PrefetchMain final : public xthread::SeatMain<PrefetchMain> {
    TASTY_SEAT_RESIDENT(Prefetch);

public:
    PrefetchMain(
        PrefetchWires& wires,
        xthread::SeatParkFds<SeatTag::Prefetch> fds,
        xthread::PauseLatch& pause
    ) noexcept
        : worker_(wires),
          pause_(pause),
          stop_(fds.stop()),
          park_(wires.wake.flag(), stop_) {}

    PrefetchMain(const PrefetchMain&) = delete;
    PrefetchMain& operator=(const PrefetchMain&) = delete;
    PrefetchMain(PrefetchMain&&) = delete;
    PrefetchMain& operator=(PrefetchMain&&) = delete;

    void start() noexcept;

    void serve() noexcept;

    [[nodiscard]] bool idle() const noexcept { return stopping() || worker_.idle(); }

    [[nodiscard]] bool stopping() const noexcept { return stop_.ever_requested(); }

    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept { return worker_.park_ms(); }

    [[nodiscard]] xthread::SeatPark& park() noexcept { return park_; }

    [[nodiscard]] bool paused() noexcept { return pause_.observe(pause_seen_, *this); }

    [[nodiscard]] bool pause_pending() const noexcept { return pause_.pending(); }

    void settle() noexcept { worker_.release(); }

    void on_pause() noexcept { worker_.park_now(); }

    void on_resume() noexcept {}

    [[nodiscard]] bool quiescent() const noexcept { return true; }

    [[nodiscard]] xthread::PauseLatch& pause_latch() noexcept { return pause_; }

private:
    PrefetchWorker worker_;
    xthread::PauseLatch& pause_;
    xthread::PauseLatch::Observer pause_seen_{};
    const xthread::WakeFlag& stop_;
    xthread::SeatPark park_;
};

static_assert(xthread::SeatBody<PrefetchMain>);

}
