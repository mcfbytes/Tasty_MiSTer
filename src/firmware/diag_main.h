// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>

#include "diag_sampler.h"
#include "host_vitals_probe.h"
#include "infra/error.h"
#include "infra/xthread/park_fds.h"
#include "infra/park_timeout.h"
#include "os/raw_monotonic_clock.h"
#include "infra/seat.h"
#include "infra/prelude.h"
#include "infra/xthread/seat_main.h"
#include "infra/xthread/seat_park.h"
#include "infra/xthread/wake_flag.h"
#include "hal/thread_map.h"
#include "infra/opt_ref.h"
#include "zone_watch.h"

namespace mister::fw {

inline constexpr std::chrono::milliseconds kDiagSlice{50};

class DiagMain final : public xthread::SeatMain<DiagMain> {
    TASTY_SEAT_RESIDENT(Diag);

public:
    static constexpr SeatTag kSeat = SeatTag::Diag;

    DiagMain(
        DiagSampler& sampler,
        HostVitalsProbe& vitals,
        xthread::SeatParkFds<SeatTag::Diag> fds,
        infra::OptRef<ZoneWatch> zone = {}
    ) noexcept
        : sampler_(sampler),
          vitals_(vitals),
          zone_(zone),
          wake_(fds.wake()),
          stop_(fds.stop()),
          park_(wake_, stop_, zone ? zone->fd() : -1) {}

    DiagMain(const DiagMain&) = delete;
    DiagMain& operator=(const DiagMain&) = delete;
    DiagMain(DiagMain&&) = delete;
    DiagMain& operator=(DiagMain&&) = delete;

    void latch() noexcept { sampler_.latch_input(); }

    void start() noexcept;

    void serve() noexcept;

    [[nodiscard]] bool idle() const noexcept { return true; }

    [[nodiscard]] bool stopping() const noexcept { return stop_.ever_requested(); }

    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept { return rest_ms_; }

    [[nodiscard]] xthread::SeatPark& park() noexcept { return park_; }

    [[nodiscard]] bool paused() noexcept { return false; }

    [[nodiscard]] bool pause_pending() const noexcept { return false; }

    void settle() noexcept;

private:
    DiagSampler& sampler_;
    HostVitalsProbe& vitals_;
    infra::OptRef<ZoneWatch> zone_;
    xthread::WakeFlag& wake_;
    const xthread::WakeFlag& stop_;
    xthread::SeatPark park_;
    std::uint32_t slice_ = 0;
    infra::ParkTimeout rest_ms_{};
    os::RawMonotonicClock::time_point slice_end_{};
    bool final_sampled_ = false;

    static constexpr infra::ParkTimeout kSliceCeiling{kDiagSlice};
};

static_assert(xthread::SeatBody<DiagMain>);

}
