// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "infra/seat.h"
#include "ui/connect_slot_plan.h"

namespace mister::ui {

struct HdPlanInputs;

class CountryPickPlan final : public ConnectSlotPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit CountryPickPlan(const HdPlanInputs& in);

    PageId id() const override;
    std::string_view title() const override;
    ConnectDemand connect_demand() const override;

    bool slot_shown(SlotId slot, const PageView& at) const override;
    app::hd::PageDescription::Row slot_describe(SlotId slot, const PageView& at) const override;
    Transition slot_select(SlotId slot, PageCall& at) override;
};

}
