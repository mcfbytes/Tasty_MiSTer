// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <vector>

#include "infra/seat.h"
#include "svc/connect/bt_device_view.h"
#include "ui/connect_slot_plan.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"

namespace mister::ui {

class BluetoothPlan final : public ConnectSlotPlan, public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit BluetoothPlan(const HdPlanInputs& in);

    PageId id() const override;
    std::string_view title() const override;
    RowCount pinned() const noexcept override;
    ConnectDemand connect_demand() const override;

    bool slot_shown(SlotId slot) const override;
    app::hd::PageDescription::Row slot_describe(SlotId slot) const override;
    Transition slot_select(SlotId slot) override;
    Transition slot_confirmed(SlotId slot, RowIndex choice) override;

    RowCx row_cx() const override;
    Footnote footnote(const IRow& focused) const override;
    infra::Tally refusals() const noexcept override;
    Shown shown(svc::SettingId id) const override;
    void step(svc::SettingId id, CycleDir dir) override;
    Transition open(svc::SettingId id) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit) override;

private:
    SettingAccess access_;
    infra::Tally setting_refusals_{};

    ISettingHost& host_{*this};
    std::vector<std::unique_ptr<IRow>> settings_;
    std::vector<std::reference_wrapper<IRow>> setting_refs_;

    bool name_revealed_ = false;
    bool address_revealed_ = false;
    std::array<bool, svc::connect::BtDeviceView::kRows> device_revealed_{};
};

}
