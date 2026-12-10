// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <deque>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

#include "app/core_name.h"
#include "app/hd/page_description.h"
#include "app/host_vitals.h"
#include "infra/seat.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_slot_row.h"
#include "ui/hd_slots.h"
#include "ui/row.h"
#include "ui/slot_id.h"
#include "ui/status_pane.h"
#include "ui/transition.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdStatusPlan final : public IHdPlan, private IHdSlots {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdStatusPlan(const HdPlanInputs& in);
    HdStatusPlan(const HdStatusPlan&) = delete;
    HdStatusPlan& operator=(const HdStatusPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    void refresh(const SystemFacts& facts, const SessionFacts& session) override;
    [[nodiscard]] app::StatusDemand status_demand() const override;

private:
    [[nodiscard]] bool slot_shown(SlotId slot) const override;
    [[nodiscard]] app::hd::PageDescription::Row slot_describe(SlotId slot) const override;
    Transition slot_select(SlotId slot) override;

    [[nodiscard]] app::hd::PageDescription::Row network_row_() const;
    [[nodiscard]] app::hd::PageDescription::Row controllers_row_() const;
    [[nodiscard]] app::hd::PageDescription::Row storage_row_() const;
    [[nodiscard]] app::hd::PageDescription::Row system_row_() const;
    [[nodiscard]] app::hd::PageDescription::Row core_row_() const;
    [[nodiscard]] app::hd::PageDescription::Row date_time_row_() const;
    [[nodiscard]] app::hd::PageDescription::Row ini_row_() const;

    PageContext& ctx_;
    StatusWait wait_;
    app::CoreName core_name_{};
    std::deque<HdSlotRow> slots_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
