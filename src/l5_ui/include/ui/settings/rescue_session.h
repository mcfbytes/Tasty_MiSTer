// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/event.h"
#include "app/trial.h"
#include "app/types.h"
#include "app/ui_request_ring.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/config/safe_picture.h"

namespace mister::ui {

class RescueSession {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit RescueSession(infra::OptRef<app::UiRequestRing> asks) noexcept : asks_(asks) {}

    RescueSession(const RescueSession&) = delete;
    RescueSession& operator=(const RescueSession&) = delete;

    [[nodiscard]] bool ask(app::RescueAct act) noexcept;

    void on(const app::Event::RescueAnswered& ans, proto::CorrelationTag tag) noexcept;

    [[nodiscard]] bool active() const noexcept { return active_; }

    [[nodiscard]] bool kept() const noexcept { return kept_; }

    [[nodiscard]] bool take_reload() noexcept;

    [[nodiscard]] bool awaiting() const noexcept { return sent_.has_value(); }

    [[nodiscard]] svc::SafeAnalogStep analog() const noexcept { return analog_; }

    [[nodiscard]] std::optional<app::RescueVerdict> last_verdict() const noexcept {
        return verdict_;
    }

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    infra::OptRef<app::UiRequestRing> asks_;
    std::optional<proto::CorrelationTag> sent_{};
    std::optional<app::RescueAct> sent_act_{};
    std::optional<app::RescueVerdict> verdict_{};
    svc::SafeAnalogStep analog_{};
    bool active_ = false;
    bool kept_ = false;
    bool reload_owed_ = false;
    infra::Tally refusals_{};
};

}
