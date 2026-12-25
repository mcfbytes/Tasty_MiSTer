// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <utility>

#include "app/api/api_host.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/seat_main.h"
#include "infra/xthread/seat_park.h"
#include "infra/xthread/wake_flag.h"

namespace mister::app::api {

class ApiMain final : public xthread::SeatMain<ApiMain> {
    TASTY_SEAT_RESIDENT(Api);

public:
    ApiMain(ApiHost& host, xthread::ParkFds fds) noexcept
        : host_(host),
          wake_(fds.wake()),
          stop_(std::move(fds).take_stop()),
          park_(wake_, stop_, host_.epoll().fd()) {}

    ApiMain(const ApiMain&) = delete;
    ApiMain& operator=(const ApiMain&) = delete;
    ApiMain(ApiMain&&) = delete;
    ApiMain& operator=(ApiMain&&) = delete;

    void start() noexcept;

    void stop() noexcept { stop_.request(); }

    void serve() noexcept { host_.serve(); }

    [[nodiscard]] bool idle() const noexcept { return stopping() || host_.idle(); }

    [[nodiscard]] bool stopping() const noexcept { return stop_.ever_requested(); }

    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept { return host_.park_ms(); }

    [[nodiscard]] xthread::SeatPark& park() noexcept { return park_; }

    [[nodiscard]] bool paused() noexcept { return false; }

    [[nodiscard]] bool pause_pending() const noexcept { return false; }

    void settle() noexcept { host_.stop(); }

private:
    ApiHost& host_;
    xthread::WakeFlag& wake_;
    xthread::WakeFlag stop_;
    xthread::SeatPark park_;
};

static_assert(xthread::SeatBody<ApiMain>);

}
