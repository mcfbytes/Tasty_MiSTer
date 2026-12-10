// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "infra/seat.h"
#include "os/connect/ssid.h"
#include "ui/connect_slot_plan.h"

namespace mister::ui {

class WifiAdvancedPlan final : public ConnectSlotPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit WifiAdvancedPlan(const HdPlanInputs& in);

    PageId id() const override;
    std::string_view title() const override;
    ConnectDemand connect_demand() const override;

    bool slot_shown(SlotId slot) const override;
    app::hd::PageDescription::Row slot_describe(SlotId slot) const override;
    Transition slot_select(SlotId slot) override;
    Transition slot_confirmed(SlotId slot, RowIndex choice) override;
    Transition slot_entered(SlotId slot, const TextEntryResult& result) override;

private:
    os::connect::Ssid hidden_{};

    bool name_revealed_ = false;
    bool bssid_revealed_ = false;
};

}
