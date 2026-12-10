// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <functional>
#include <span>
#include <vector>

#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/connect_slot_plan.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"
#include "ui/settings/setting_row.h"

namespace mister::ui {

class NetworkPlan final : public ConnectSlotPlan, public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit NetworkPlan(const HdPlanInputs& in);

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCx row_cx() const override;
    RowCount pinned() const noexcept override;
    Footnote footnote(const IRow& focused) const override;
    infra::Tally refusals() const noexcept override;
    ConnectDemand connect_demand() const override;

    bool slot_shown(SlotId slot) const override;
    app::hd::PageDescription::Row slot_describe(SlotId slot) const override;
    Transition slot_select(SlotId slot) override;

    Shown shown(svc::SettingId id) const override;
    void step(svc::SettingId id, CycleDir dir) override;
    Transition open(svc::SettingId id) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit) override;

private:
    SettingAccess access_;
    SettingRow privacy_{svc::SettingId::HdStreamPrivacy};
    infra::Tally refusals_{};

    ISettingHost& host_{*this};

    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
