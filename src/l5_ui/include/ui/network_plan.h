// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <memory>
#include <optional>

#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/connect_slot_plan.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"
#include "ui/settings/setting_row.h"

namespace mister::ui {

struct HdPlanInputs;

class NetworkPlan final : public ConnectSlotPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit NetworkPlan(const HdPlanInputs& in);

    PageId id() const override;
    std::string_view title() const override;
    RowCount pinned() const noexcept override;
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
    ConnectDemand connect_demand() const override;

    bool slot_shown(SlotId slot, const PageView& at) const override;
    app::hd::PageDescription::Row slot_describe(SlotId slot, const PageView& at) const override;
    Transition slot_select(SlotId slot, PageCall& at) override;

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
    std::unique_ptr<IRow> privacy_;
};

}
