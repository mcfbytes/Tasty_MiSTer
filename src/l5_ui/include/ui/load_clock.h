// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>

#include "app/load_estimate.h"
#include "app/hd/page_description.h"
#include "infra/percent.h"
#include "infra/seat.h"
#include "os/clock.h"

namespace mister::ui {

class LoadClock final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Gauge = app::hd::PageDescription::Gauge;

    static constexpr std::chrono::milliseconds kShowDelay{500};

    static constexpr std::chrono::milliseconds kMinShown{600};

    static constexpr std::chrono::milliseconds kDoneBeat{250};

    static constexpr std::chrono::seconds kOutlived{2};

    static constexpr std::chrono::seconds kStall{30};

    enum class Start : std::uint8_t { Cold, Warm };

    void begin(os::RawMonotonicClock::time_point now, Start start) noexcept;

    void forecast(os::RawMonotonicClock::time_point now, app::LoadEstimate::Band band) noexcept;

    void sample(os::RawMonotonicClock::time_point now, infra::Percent fill) noexcept;

    void transfer_done(os::RawMonotonicClock::time_point now) noexcept;

    void finish(os::RawMonotonicClock::time_point now) noexcept;

    void tick(os::RawMonotonicClock::time_point now) noexcept;

    [[nodiscard]] bool active() const noexcept { return phase_ != Phase::Idle; }

    [[nodiscard]] bool shown() const noexcept {
        return phase_ == Phase::Showing || phase_ == Phase::Holding;
    }

    [[nodiscard]] bool holding() const noexcept { return phase_ == Phase::Holding; }

    [[nodiscard]] Gauge gauge() const noexcept { return gauge_; }

private:
    enum class Phase : std::uint8_t { Idle, Waiting, Showing, Holding };

    Phase phase_ = Phase::Idle;
    Gauge gauge_{};
    os::RawMonotonicClock::time_point began_at_{};
    os::RawMonotonicClock::time_point show_at_{};
    os::RawMonotonicClock::time_point shown_at_{};
    os::RawMonotonicClock::time_point retire_at_{};
    os::RawMonotonicClock::time_point heard_at_{};
};

}
