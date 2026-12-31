// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/host_vitals.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/hd_rows/hd_value_row.h"
#include "ui/scripts_entry.h"
#include "ui/system_facts.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdAboutState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdAboutState(const SessionFacts& session);
    HdAboutState(const HdAboutState&) = delete;
    HdAboutState& operator=(const HdAboutState&) = delete;

    struct Credit {
        std::string_view label;
        std::string_view value;
    };

    struct AboutFacts {
        std::string version;
        std::string os_version;
        std::string kernel;
        std::string real_time;
        std::string storage;
        friend bool operator==(const AboutFacts&, const AboutFacts&) = default;
    };

    class LicenceRow final : public IStateRow<HdAboutState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit LicenceRow(Credit credit) noexcept : credit_(credit) {}

        app::hd::PageDescription::Row describe(
            const HdAboutState&,
            const RowView& cx
        ) const override;
        Transition select(HdAboutState&, const RowCx& cx) override;

    private:
        Credit credit_;
    };

    class SoftwareRow final : public IStateRow<HdAboutState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        app::hd::PageDescription::Row describe(
            const HdAboutState&,
            const RowView& cx
        ) const override;
        Transition select(HdAboutState&, const RowCx& cx) override;
    };

    Transition open_licences_(PageCall& at);
    ScriptsEntry scripts_entry_;

    bool offers_scripts_;
    AboutFacts shown_{};
    infra::Tally refusals_{};
};

class HdAboutPlan final : public HdRowPlan<HdAboutState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdAboutPlan(const HdPlanInputs& in);
    HdAboutPlan(const HdAboutPlan&) = delete;
    HdAboutPlan& operator=(const HdAboutPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;

    void refresh(PageCall& at) override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;

    [[nodiscard]] app::StatusDemand status_demand() const override;

private:
    using AboutFacts = HdAboutState::AboutFacts;

    [[nodiscard]] AboutFacts about_of(const SystemFacts& facts, const PageView& at) const;
    void build_();
};

}
