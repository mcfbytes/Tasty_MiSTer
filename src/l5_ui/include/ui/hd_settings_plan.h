// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "app/host_vitals.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "ui/page_id.h"
#include "ui/row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_group.h"
#include "ui/transition.h"
#include "svc/types.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdSettingsState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdSettingsState(const HdPlanInputs& in);
    HdSettingsState(const HdSettingsState&) = delete;
    HdSettingsState& operator=(const HdSettingsState&) = delete;

    using State = decltype(app::hd::PageDescription::Row::value);

    struct States {
        State picture{};
        State network{};
        State storage{};
        State changed{};
        friend bool operator==(const States&, const States&) = default;
    };

    SettingAccess access_;
    infra::Tally refusals_{};
    States states_{};
};

class HdSettingsPlan final : public HdRowPlan<HdSettingsState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdSettingsPlan(const HdPlanInputs& in);
    HdSettingsPlan(const HdSettingsPlan&) = delete;
    HdSettingsPlan& operator=(const HdSettingsPlan&) = delete;

    PageId id() const override;

    PageFacts facts() const override;
    std::string_view title() const override;

    Footnote row_footnote(RowIndex i, const PageView& at) const override;

    void on_focus_moved(PageCall& at) override;

    [[nodiscard]] bool rail() const noexcept override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;

    void refresh(PageCall& at) override;
    [[nodiscard]] app::StatusDemand status_demand() const override;

private:
    using States = HdSettingsState::States;

    [[nodiscard]] std::string_view state_of_(SettingGroup group) const;
    [[nodiscard]] States read_states_(const PageView& at) const;
    void build_();
};

}
