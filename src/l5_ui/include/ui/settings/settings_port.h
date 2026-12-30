// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>

#include "app/types.h"
#include "app/event.h"
#include "app/ini_parse.h"
#include "app/settings_view.h"
#include "app/ui_request_ring.h"
#include "hal/rate_method.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "svc/config/ini_edit.h"
#include "svc/config/setting_traits.h"
#include "svc/config/setting_value.h"
#include "svc/config_snapshot.h"
#include "ui/settings/recent_edits.h"
#include "ui/settings/rescue_session.h"
#include "ui/settings/trial_session.h"

namespace mister::ui {

class SettingsPort {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Time = os::RawMonotonicClock::time_point;

    static constexpr std::chrono::milliseconds kQuiet{500};

    static constexpr std::size_t kPendingSlots = 8;

    struct Wiring {
        const app::ConfigCell& config;
        const app::SettingsViewCell& view;
        infra::OptRef<app::UiRequestRing> asks;

        infra::OptRef<const hal::RateFactsCell> rate{};
    };

    struct Moved {
        bool any = false;
        bool config = false;
    };

    explicit SettingsPort(const Wiring& w);
    SettingsPort(const SettingsPort&) = delete;
    SettingsPort& operator=(const SettingsPort&) = delete;

    Moved pump(Time now) noexcept;

    [[nodiscard]] bool flush() noexcept;

    [[nodiscard]] bool edits_sent_first() noexcept;

    [[nodiscard]] bool take_unsent_notice() noexcept;

    [[nodiscard]] bool pending(Time now) const noexcept;

    [[nodiscard]] bool queued() const noexcept;

    [[nodiscard]] bool set(const svc::IniEdit& edit, Time now) noexcept;

    [[nodiscard]] RecentEdits& recent() noexcept { return *recent_; }

    [[nodiscard]] const RecentEdits& recent() const noexcept { return *recent_; }

    [[nodiscard]] bool undo_recent(RowIndex at, Time now) noexcept;

    void on(const app::Event::SettingWritten& done, proto::CorrelationTag tag) noexcept;

    void on(const app::Event::TrialAnswered& ans, proto::CorrelationTag tag) noexcept;
    void on(const app::Event::RescueAnswered& ans, proto::CorrelationTag tag) noexcept;

    void core_loaded() noexcept;

    [[nodiscard]] TrialSession& trial() noexcept { return trial_; }

    [[nodiscard]] const TrialSession& trial() const noexcept { return trial_; }

    [[nodiscard]] RescueSession& rescue() noexcept { return rescue_; }

    [[nodiscard]] const RescueSession& rescue() const noexcept { return rescue_; }

    [[nodiscard]] const svc::ConfigSnapshot& config() const noexcept { return *config_; }

    [[nodiscard]] const app::SettingsView& view() const noexcept { return *view_; }

    [[nodiscard]] const hal::RateFacts& rate() const noexcept { return rate_; }

    [[nodiscard]] bool rate_board() const noexcept { return rate_cell_.has_value(); }

    [[nodiscard]] std::optional<svc::SettingValue> pending_value(svc::SettingId id) const noexcept;

    [[nodiscard]] svc::SettingValue in_force(svc::SettingId id) const;

    [[nodiscard]] svc::SettingVerdict last_verdict(svc::SettingId id) const noexcept;

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

    [[nodiscard]] svc::ApplyClass awaiting(svc::SettingId id) const noexcept;

    [[nodiscard]] svc::ApplyClass awaiting_any() const noexcept;

private:
    struct Slot {
        svc::IniEdit edit{};
        Time last_touch{};
        proto::CorrelationTag sent{};
        bool used = false;
    };

    struct KeyState {
        svc::SettingVerdict verdict = svc::SettingVerdict::Written;
        svc::ApplyClass awaiting = svc::ApplyClass::Live;
    };

    [[nodiscard]] infra::OptRef<Slot> oldest_unsent_() noexcept;

    [[nodiscard]] bool send_(Slot& slot) noexcept;

    [[nodiscard]] bool queue_(const svc::IniEdit& edit, Time now) noexcept;

    [[nodiscard]] std::optional<svc::IniEdit> undo_of_(const svc::IniEdit& made) const noexcept;

    app::ConfigCell::Reader config_reader_{};
    app::SettingsViewCell::Reader view_reader_{};
    const app::ConfigCell& config_cell_;
    const app::SettingsViewCell& view_cell_;
    infra::OptRef<app::UiRequestRing> asks_;
    infra::OptRef<const hal::RateFactsCell> rate_cell_;
    hal::RateFactsCell::Reader rate_reader_{};
    hal::RateFacts rate_{};
    TrialSession trial_;
    RescueSession rescue_;

    std::unique_ptr<svc::ConfigSnapshot> config_;
    std::unique_ptr<svc::ConfigSnapshot> config_scratch_;
    std::unique_ptr<app::SettingsView> view_;
    std::unique_ptr<app::SettingsView> view_scratch_;

    std::unique_ptr<RecentEdits> recent_;
    std::array<Slot, kPendingSlots> slots_{};
    std::array<KeyState, svc::kSettingCount> keys_{};
    infra::Tally refusals_{};
    bool unsent_notice_ = false;
};

}
