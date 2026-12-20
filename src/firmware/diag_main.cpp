// SPDX-License-Identifier: GPL-3.0-or-later
#include "diag_main.h"

#include <chrono>

#include "os/raw_monotonic_clock.h"

namespace mister::fw {

void DiagMain::start() noexcept {
    TASTY_SEAT_BODY(DiagMain);
    loop_();
}

void DiagMain::serve() noexcept {

    if (zone_ && park_.extra_ready() && !stopping()) {
        if (!zone_->serve())
            park_.mute_extra(true);
        const os::RawMonotonicClock::duration unslept = slice_end_ - os::RawMonotonicClock::now();
        if (unslept > os::RawMonotonicClock::duration::zero()) {
            rest_ms_ = infra::park_timeout_for(unslept, kSliceCeiling);
            return;
        }
    }
    const std::chrono::milliseconds period = sampler_.sample_period();
    if (slice_ == 0 || stopping()) {
        sampler_.sample(stopping());
        if (stopping()) {
            final_sampled_ = true;
            return;
        }
        if (period == std::chrono::milliseconds::zero()) {
            rest_ms_ = infra::kNoWait;
            return;
        }
    }
    sampler_.answer();
    vitals_.serve(os::RawMonotonicClock::now());
    const std::chrono::milliseconds slept = kDiagSlice * slice_;
    const std::chrono::milliseconds left = period > slept ? period - slept
                                                          : std::chrono::milliseconds::zero();
    rest_ms_ = std::chrono::duration_cast<infra::ParkTimeout>(
        left < kDiagSlice ? left : kDiagSlice
    );
    slice_end_ = os::RawMonotonicClock::now() + rest_ms_;
    slice_ = slept + kDiagSlice >= period ? 0u : slice_ + 1u;
}

void DiagMain::settle() noexcept {
    if (!final_sampled_)
        sampler_.sample(true);
    sampler_.render_final();
}

}
