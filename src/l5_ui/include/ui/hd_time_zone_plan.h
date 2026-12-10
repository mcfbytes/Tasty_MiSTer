// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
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

class HdTimeZonePlan final : public ConnectSlotPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdTimeZonePlan(const HdPlanInputs& in);
    HdTimeZonePlan(const HdTimeZonePlan&) = delete;
    HdTimeZonePlan& operator=(const HdTimeZonePlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    void refresh(const SystemFacts& facts, const SessionFacts& session) override;
    [[nodiscard]] app::StatusDemand status_demand() const override;
    Footnote footnote(const IRow& focused) const override;
    infra::Tally refusals() const noexcept override;

    bool slot_shown(SlotId slot) const override;
    app::hd::PageDescription::Row slot_describe(SlotId slot) const override;
    Transition slot_select(SlotId slot) override;

    Transition on_tick() override;

private:
    [[nodiscard]] std::optional<app::HostEditVerdict> verdict_() const;

    infra::Tally host_refusals_{};
    std::optional<SlotId> chosen_{};
    proto::CorrelationTag asked_{};
};

}
