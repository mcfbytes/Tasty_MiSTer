// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/load_clock.h"

#include <algorithm>

namespace mister::ui {

void LoadClock::begin(os::RawMonotonicClock::time_point now, Start start) noexcept {
    TASTY_SEAT_BODY(LoadClock);
    heard_at_ = now;
    gauge_ = Gauge{};
    if (shown()) {
        phase_ = Phase::Showing;
        return;
    }
    if (phase_ == Phase::Waiting && start == Start::Cold)
        return;
    phase_ = Phase::Waiting;
    began_at_ = now;
    show_at_ = start == Start::Warm ? now : now + kShowDelay;
    tick(now);
}

void LoadClock::forecast(
    os::RawMonotonicClock::time_point now,
    app::LoadEstimate::Band band
) noexcept {
    TASTY_SEAT_BODY(LoadClock);
    if (phase_ != Phase::Waiting)
        return;
    switch (band) {
        case app::LoadEstimate::Band::Long:
            show_at_ = now;
            break;
        case app::LoadEstimate::Band::Short:
            show_at_ = began_at_ + kOutlived;
            break;
        case app::LoadEstimate::Band::Middle:
            show_at_ = began_at_ + kShowDelay;
            break;
    }
    tick(now);
}

void LoadClock::sample(os::RawMonotonicClock::time_point now, app::Percent fill) noexcept {
    TASTY_SEAT_BODY(LoadClock);
    if (phase_ == Phase::Idle || phase_ == Phase::Holding)
        return;
    heard_at_ = now;
    gauge_ = Gauge{.kind = Gauge::Kind::Determinate, .fill = fill};
}

void LoadClock::transfer_done(os::RawMonotonicClock::time_point now) noexcept {
    TASTY_SEAT_BODY(LoadClock);
    if (phase_ == Phase::Idle || phase_ == Phase::Holding)
        return;
    heard_at_ = now;
    gauge_ = Gauge{};
}

void LoadClock::finish(os::RawMonotonicClock::time_point now) noexcept {
    TASTY_SEAT_BODY(LoadClock);
    switch (phase_) {
        case Phase::Idle:
        case Phase::Holding:
            return;
        case Phase::Waiting:
            phase_ = Phase::Idle;
            return;
        case Phase::Showing:
            break;
    }
    phase_ = Phase::Holding;
    constexpr std::uint8_t kWhole = 100;
    gauge_ = Gauge{.kind = Gauge::Kind::Complete, .fill = app::Percent::of(kWhole)};
    retire_at_ = std::max(shown_at_ + kMinShown, now + kDoneBeat);
}

void LoadClock::tick(os::RawMonotonicClock::time_point now) noexcept {
    TASTY_SEAT_BODY(LoadClock);
    switch (phase_) {
        case Phase::Idle:
            return;
        case Phase::Holding:
            if (now >= retire_at_)
                phase_ = Phase::Idle;
            return;
        case Phase::Waiting:
        case Phase::Showing:
            break;
    }
    if (now - heard_at_ >= kStall) {
        phase_ = Phase::Idle;
        return;
    }
    if (phase_ == Phase::Waiting && now >= show_at_) {
        phase_ = Phase::Showing;
        shown_at_ = now;
    }
}

}
