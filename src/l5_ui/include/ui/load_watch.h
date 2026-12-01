// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>
#include <string_view>

#include "app/load_estimate.h"
#include "app/hd/page_description.h"
#include "app/ui_request_ring.h"
#include "cores/progress.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/load_clock.h"

namespace mister::ui {

class LoadWatch final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Inputs {
        os::RawMonotonicClock::time_point now{};

        infra::OptRef<const app::UiRequestRing> asks{};

        cores::Progress progress{};
        infra::Tally heard{};

        struct Forecast {
            app::LoadEstimate estimate{};
            proto::CorrelationTag tag{};
            infra::Tally heard{};
        };

        Forecast forecast{};

        bool warm = false;

        std::string_view core{};
    };

    void round(const Inputs& in) noexcept;

    [[nodiscard]] bool active() const noexcept { return clock_.active(); }

    [[nodiscard]] bool shown() const noexcept { return clock_.shown(); }

    void describe(app::hd::PageDescription& out) const noexcept;

    [[nodiscard]] const LoadClock& clock() const noexcept { return clock_; }

private:
    struct Asked {
        infra::OptRef<const app::UiRequestRing::Pending> core{};
        infra::OptRef<const app::UiRequestRing::Pending> game{};

        [[nodiscard]] bool any() const noexcept { return core.has_value() || game.has_value(); }
    };

    void name_(const Asked& asked, std::string_view loaded) noexcept;

    void forecast_(const Inputs& in) noexcept;

    LoadClock clock_{};

    bool asked_ = false;

    proto::CorrelationTag from_ = proto::kUncaused;

    std::optional<os::RawMonotonicClock::time_point> answered_at_{};
    infra::Tally forecasts_seen_{};

    std::optional<app::LoadEstimate::Band> after_answer_{};

    proto::CorrelationTag last_seen_ = proto::kUncaused;
    infra::Tally begun_seen_{};
    infra::Tally heard_seen_{};
    decltype(app::hd::PageDescription::title) title_{};
    decltype(app::hd::PageDescription::crumb) system_{};
};

}
