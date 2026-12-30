// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "app/host_vitals.h"
#include "app/services_view.h"
#include "app/types.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/connect_slot_plan.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

[[nodiscard]] std::string_view host_edit_words(
    app::HostEdit edit,
    app::HostEditVerdict verdict
) noexcept;

[[nodiscard]] std::optional<app::SwitchValue> switch_value(
    const PageContext& ctx,
    app::ServiceSwitch which
);

class HdServicesPlan final : public ConnectSlotPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdServicesPlan(const HdPlanInputs& in);
    HdServicesPlan(const HdServicesPlan&) = delete;
    HdServicesPlan& operator=(const HdServicesPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    void refresh(PageCall& at) override;
    [[nodiscard]] app::StatusDemand status_demand() const override;
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    infra::Tally refusals() const noexcept override;

    bool slot_shown(SlotId slot, const PageView& at) const override;
    app::hd::PageDescription::Row slot_describe(SlotId slot, const PageView& at) const override;
    Transition slot_select(SlotId slot, PageCall& at) override;
    Transition slot_confirmed(SlotId slot, RowIndex choice, PageCall& at) override;

private:
    [[nodiscard]] std::optional<app::ServiceSwitch> switch_of(SlotId slot) const noexcept;

    bool write_(app::ServiceSwitch which, app::SwitchValue value, PageCall& at);

    void read_(PageCall& at);

    infra::Tally host_refusals_{};

    app::ServiceSwitch asked_which_ = app::ServiceSwitch::kCount;
    app::SwitchValue asked_value_ = app::SwitchValue::Off;
    proto::CorrelationTag sent_{};
};

}
