// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

#include "infra/seat.h"
#include "svc/connect/bt_device_view.h"
#include "ui/connect_slot_plan.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"

namespace mister::ui {

struct HdPlanInputs;

class BluetoothPlan final : public ConnectSlotPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit BluetoothPlan(const HdPlanInputs& in);

    PageId id() const override;
    std::string_view title() const override;
    RowCount pinned() const noexcept override;
    ConnectDemand connect_demand() const override;

    bool slot_shown(SlotId slot, const PageView& at) const override;
    app::hd::PageDescription::Row slot_describe(SlotId slot, const PageView& at) const override;
    Transition slot_select(SlotId slot, PageCall& at) override;
    Transition slot_confirmed(SlotId slot, RowIndex choice, PageCall& at) override;

    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;

private:
    class SettingsHost final : public ISettingHost {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Shown shown(svc::SettingId id, const PageView& at) const override;
        void step(svc::SettingId id, CycleDir dir, PageCall& at) override;
        Transition open(svc::SettingId id, PageCall& at) override;
        void refuse() override;
        void set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) override;

        SettingAccess access_;
        infra::Tally refusals_{};
    };

    infra::OptRef<IRow> setting_row_(RowIndex at) const override;
    RowView setting_view_(const PageView& at) const override;
    RowCx setting_cx_(PageCall& at) override;

    SettingsHost host_;
    std::vector<std::unique_ptr<IRow>> settings_;

    bool name_revealed_ = false;
    bool address_revealed_ = false;
    std::array<bool, svc::connect::BtDeviceView::kRows> device_revealed_{};
};

}
