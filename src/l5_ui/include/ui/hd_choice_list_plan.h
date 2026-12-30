// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "app/load_choice_ask.h"
#include "cores/load_choice.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdChoiceListState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    HdChoiceListState();
    HdChoiceListState(const HdChoiceListState&) = delete;
    HdChoiceListState& operator=(const HdChoiceListState&) = delete;

    class ChoiceRow final : public IStateRow<HdChoiceListState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ChoiceRow(cores::LoadChoice choice) noexcept : choice_(choice) {}

        app::hd::PageDescription::Row describe(
            const HdChoiceListState&,
            const RowView& cx
        ) const override;
        Transition select(HdChoiceListState&, const RowCx& cx) override;

    private:
        cores::LoadChoice choice_;
    };

    Transition pick_(cores::LoadChoice choice, PageCall& at);

    app::LoadChoiceAsk ask_{};
    std::string title_;
    infra::Tally refusals_{};
};

class HdChoiceListPlan final : public HdRowPlan<HdChoiceListState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdChoiceListPlan(const HdPlanInputs& in);
    HdChoiceListPlan(const HdChoiceListPlan&) = delete;
    HdChoiceListPlan& operator=(const HdChoiceListPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    infra::Tally refusals() const noexcept override;
};

}
