// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "infra/seat.h"
#include "os/connect/bt_addr.h"
#include "ui/connect_slot_plan.h"

namespace mister::ui {

struct HdPlanInputs;

class BtDevicesPlan final : public ConnectSlotPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit BtDevicesPlan(const HdPlanInputs& in);

    PageId id() const override;
    std::string_view title() const override;
    bool remembers_focus() const noexcept override;
    ConnectDemand connect_demand() const override;

    bool slot_shown(SlotId slot, const PageView& at) const override;
    app::hd::PageDescription::Row slot_describe(SlotId slot, const PageView& at) const override;
    Transition slot_select(SlotId slot, PageCall& at) override;
    Transition slot_confirmed(SlotId slot, RowIndex choice, PageCall& at) override;

private:
    os::connect::BtAddr asked_{};
    bool asked_connected_ = false;
    bool removing_ = false;
};

}
