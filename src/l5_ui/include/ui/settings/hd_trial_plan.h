// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/raw_monotonic_clock.h"
#include "svc/config/ini_scope.h"
#include "svc/config/setting_edit.h"
#include "svc/config/setting_id.h"
#include "ui/hd_plan.h"

namespace mister::os {
class IClock;
}

namespace mister::ui {

struct HdPlanInputs;
class SettingsPort;
class SettingAccess;

[[nodiscard]] Transition open_trial(
    SettingAccess& access,
    svc::SettingId id,
    const svc::SettingEdit& edit,
    const svc::IniScope& scope = svc::IniScope::global()
);

class HdTrialPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Time = os::RawMonotonicClock::time_point;

    static constexpr std::chrono::seconds kNoteShown{5};

    HdTrialPlan(const HdPlanInputs& in, svc::SettingId id);

    ~HdTrialPlan() override;
    HdTrialPlan(const HdTrialPlan&) = delete;
    HdTrialPlan& operator=(const HdTrialPlan&) = delete;

    PageId id() const override;
    PageFacts facts() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    Footnote footnote(const IRow& focused) const override;
    std::optional<RowKey> preferred_focus() const noexcept override;

    bool remembers_focus() const noexcept override {
        TASTY_SEAT_BODY(HdTrialPlan);
        return false;
    }

    Transition on_tick() override;
    infra::Tally refusals() const noexcept override;

private:
    class TrialRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        enum class Kind : std::uint8_t { Value, Keep, GoBack };

        TrialRow(HdTrialPlan& plan, Kind kind) noexcept : plan_(plan), kind_(kind) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdTrialPlan& plan_;
        Kind kind_;
    };

    [[nodiscard]] bool trying_() const noexcept;

    [[nodiscard]] bool settled_() const noexcept;
    [[nodiscard]] std::optional<Time> now_() const;

    svc::SettingId id_;
    infra::OptRef<SettingsPort> port_;
    infra::OptRef<const os::IClock> clock_;

    bool offered_ = false;

    std::optional<Time> settled_at_{};
    TrialRow value_row_{*this, TrialRow::Kind::Value};
    TrialRow keep_row_{*this, TrialRow::Kind::Keep};
    TrialRow back_row_{*this, TrialRow::Kind::GoBack};
    std::array<std::reference_wrapper<IRow>, 3> rows_{value_row_, keep_row_, back_row_};
    infra::Tally refusals_{};
};

}
