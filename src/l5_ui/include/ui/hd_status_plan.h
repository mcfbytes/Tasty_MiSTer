// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/core_name.h"
#include "app/hd/page_description.h"
#include "app/host_vitals.h"
#include "infra/seat.h"
#include "ui/hd_plan.h"
#include "ui/row.h"
#include "ui/slot_id.h"
#include "ui/status_pane.h"
#include "ui/transition.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdStatusPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdStatusPlan(const HdPlanInputs& in);
    HdStatusPlan(const HdStatusPlan&) = delete;
    HdStatusPlan& operator=(const HdStatusPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    [[nodiscard]] RowCount row_count() const override;
    [[nodiscard]] bool row_shown(RowIndex i, const PageView& at) const override;
    [[nodiscard]] app::hd::PageDescription::Row row_describe(
        RowIndex i,
        const PageView& at
    ) const override;
    Transition row_select(RowIndex i, PageCall& at) override;
    void refresh(PageCall& at) override;
    [[nodiscard]] app::StatusDemand status_demand() const override;

private:
    [[nodiscard]] app::hd::PageDescription::Row network_row_(const PageView& at) const;
    [[nodiscard]] app::hd::PageDescription::Row controllers_row_(const PageView& at) const;
    [[nodiscard]] app::hd::PageDescription::Row storage_row_(const PageView& at) const;
    [[nodiscard]] app::hd::PageDescription::Row system_row_(const PageView& at) const;
    [[nodiscard]] app::hd::PageDescription::Row core_row_() const;
    [[nodiscard]] app::hd::PageDescription::Row date_time_row_(const PageView& at) const;
    [[nodiscard]] app::hd::PageDescription::Row ini_row_(const PageView& at) const;
    StatusWait wait_;
    app::CoreName core_name_{};
};

}
