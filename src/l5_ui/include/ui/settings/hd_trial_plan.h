// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/raw_monotonic_clock.h"
#include "svc/config/setting_id.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"

namespace mister::os {
class IClock;
}

namespace mister::ui {

struct HdPlanInputs;
class SettingsPort;

struct HdTrialState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    HdTrialState(const HdPlanInputs& in, svc::SettingId id);
    HdTrialState(const HdTrialState&) = delete;
    HdTrialState& operator=(const HdTrialState&) = delete;

    using Time = os::RawMonotonicClock::time_point;

    static constexpr std::chrono::seconds kNoteShown{5};

    class TrialRow final : public IStateRow<HdTrialState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        enum class Kind : std::uint8_t { Value, Keep, GoBack };

        explicit TrialRow(Kind kind) noexcept : kind_(kind) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const HdTrialState&,
            const RowView& cx
        ) const override;
        Transition select(HdTrialState&, const RowCx& cx) override;

    private:
        Kind kind_;
    };

    [[nodiscard]] bool trying_(const PageView& at) const noexcept;

    [[nodiscard]] bool settled_(const PageView& at) const noexcept;
    [[nodiscard]] std::optional<Time> now_(const PageView& at) const;
    svc::SettingId id_;

    bool offered_ = false;

    std::optional<Time> settled_at_{};
    infra::Tally refusals_{};
};

class HdTrialPlan final : public HdRowPlan<HdTrialState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Time = HdTrialState::Time;
    static constexpr std::chrono::seconds kNoteShown = HdTrialState::kNoteShown;
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    HdTrialPlan(const HdPlanInputs& in, svc::SettingId id);
    HdTrialPlan(const HdTrialPlan&) = delete;
    HdTrialPlan& operator=(const HdTrialPlan&) = delete;
    PageId id() const override;
    void on_exit(PageCall& at) noexcept override;
    PageFacts facts() const override;
    std::string_view title() const override;
    std::optional<RowKey> preferred_focus(const PageView& at) const noexcept override;

    bool remembers_focus() const noexcept override {
        TASTY_SEAT_BODY(HdTrialPlan);
        return false;
    }

    Transition on_tick(PageCall& at) override;
    infra::Tally refusals() const noexcept override;
};

}
