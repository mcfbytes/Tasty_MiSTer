// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/input/input_decode.h"
#include "app/input/input_park.h"
#include "app/link_rx_channel.h"
#include "infra/error.h"
#include "infra/tally.h"
#include "infra/xthread/park_fds.h"
#include "infra/park_timeout.h"
#include "infra/xthread/pause_latch.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/seat_main.h"
#include "infra/xthread/wake_flag.h"

namespace mister::app::input {

class InputMain final : public xthread::SeatMain<InputMain> {
    TASTY_SEAT_RESIDENT(Input);

public:
    static constexpr infra::ParkTimeout kInputPollMs{50};

    InputMain(
        InputDecode& decode,
        LinkRxChannel<SeatTag::Input>& link_rx,
        xthread::SeatParkFds<SeatTag::Input> fds,
        xthread::PauseLatch& pause
    ) noexcept
        : decode_(decode),
          link_rx_(link_rx),
          pause_wake_(fds.wake()),
          stop_(fds.stop()),
          pause_(pause),
          park_(decode, pause_wake_) {}

    InputMain(const InputMain&) = delete;
    InputMain& operator=(const InputMain&) = delete;
    InputMain(InputMain&&) = delete;
    InputMain& operator=(InputMain&&) = delete;

    void latch() noexcept { decode_.latch_rules(); }

    void start() noexcept;

    void serve() noexcept;

    [[nodiscard]] bool idle() const noexcept { return link_rx_.size() == 0; }

    [[nodiscard]] bool stopping() const noexcept { return stop_.ever_requested(); }

    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept { return kInputPollMs; }

    [[nodiscard]] InputPark& park() noexcept { return park_; }

    [[nodiscard]] bool paused() noexcept {
        (void)pause_.observe(pause_seen_, *this);
        return false;
    }

    [[nodiscard]] bool pause_pending() const noexcept { return pause_.pending(); }

    void settle() noexcept {
        decode_.stop_pads();
        decode_.stop_motors();
    }

    void on_pause() noexcept;

    void on_resume() noexcept { decode_.unpark(); }

    [[nodiscard]] bool quiescent() const noexcept { return decode_.parked(); }

    [[nodiscard]] xthread::PauseLatch& pause_latch() noexcept { return pause_; }

    [[nodiscard]] infra::Tally paused_link_drops() const noexcept { return paused_link_drops_; }

private:
    void drop_link_events() noexcept;

    void pop_link_events() noexcept;

    InputDecode& decode_;
    LinkRxChannel<SeatTag::Input>& link_rx_;
    xthread::WakeFlag& pause_wake_;
    const xthread::WakeFlag& stop_;
    xthread::PauseLatch& pause_;
    xthread::PauseLatch::Observer pause_seen_{};
    infra::Tally paused_link_drops_{};
    InputPark park_;
};

static_assert(xthread::SeatBody<InputMain>);

}
