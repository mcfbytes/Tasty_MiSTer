// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "app/event.h"
#include "app/trial.h"
#include "app/types.h"
#include "app/ui_request_ring.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "svc/config/ini_edit.h"
#include "svc/config/setting_id.h"

namespace mister::ui {

class TrialSession {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Time = os::RawMonotonicClock::time_point;

    static constexpr std::chrono::seconds kCountdown{15};

    enum class Phase : std::uint8_t {
        Idle,
        Asked,
        OnTrial,
        Ending,
        NoEffect,
        Refused,
        kCount,
    };

    explicit TrialSession(infra::OptRef<app::UiRequestRing> asks) noexcept : asks_(asks) {}

    TrialSession(const TrialSession&) = delete;
    TrialSession& operator=(const TrialSession&) = delete;

    void genlock_offered(bool offered) noexcept { genlock_ = offered; }

    [[nodiscard]] bool waits_for_lock() const noexcept { return countdown_ > kCountdown; }

    [[nodiscard]] bool begin(const svc::IniEdit& edit, Time now) noexcept;

    [[nodiscard]] bool keep() noexcept;
    [[nodiscard]] bool revert() noexcept;

    void abandon() noexcept;

    bool pump(Time now) noexcept;

    void on(const app::Event::TrialAnswered& ans, proto::CorrelationTag tag) noexcept;

    [[nodiscard]] Phase phase() const noexcept { return phase_; }

    [[nodiscard]] const svc::IniEdit& edit() const noexcept { return edit_; }

    [[nodiscard]] bool live() const noexcept;

    [[nodiscard]] bool holds(svc::SettingId id) const noexcept;

    [[nodiscard]] bool due(Time now) const noexcept;

    [[nodiscard]] std::optional<std::chrono::seconds> left(Time now) const noexcept;

    [[nodiscard]] std::optional<app::TrialAnswer> last_answer() const noexcept { return answer_; }

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    [[nodiscard]] bool end_(app::TrialEndAct act) noexcept;
    void settle_(Phase to) noexcept;

    infra::OptRef<app::UiRequestRing> asks_;
    svc::IniEdit edit_{};
    bool genlock_ = false;
    std::chrono::seconds countdown_ = kCountdown;
    Phase phase_ = Phase::Idle;
    proto::CorrelationTag asked_{};
    proto::CorrelationTag ended_{};

    std::optional<Time> ends_at_{};
    std::optional<app::TrialAnswer> answer_{};

    Phase drawn_phase_ = Phase::Idle;
    std::optional<std::chrono::seconds> drawn_left_{};
    infra::Tally refusals_{};
};

}
