// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/host_vitals.h"
#include "app/types.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/connect_slot_plan.h"

namespace mister::ui {

struct HdPlanInputs;

class HdDateTimePlan final : public ConnectSlotPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdDateTimePlan(const HdPlanInputs& in);
    HdDateTimePlan(const HdDateTimePlan&) = delete;
    HdDateTimePlan& operator=(const HdDateTimePlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    void refresh(PageCall& at) override;
    [[nodiscard]] app::StatusDemand status_demand() const override;
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    infra::Tally refusals() const noexcept override;

    bool slot_shown(SlotId slot, const PageView& at) const override;
    app::hd::PageDescription::Row slot_describe(SlotId slot, const PageView& at) const override;
    Transition slot_select(SlotId slot, PageCall& at) override;

private:
    infra::Tally host_refusals_{};
    proto::CorrelationTag sent_{};
};

}
