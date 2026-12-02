// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/cores_entry.h"
#include "ui/hd_plan.h"
#include "ui/recent_row.h"
#include "ui/hd_rows/hd_gated_row.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "svc/types.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdHomePlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdHomePlan(const HdPlanInputs& in);
    HdHomePlan(const HdHomePlan&) = delete;
    HdHomePlan& operator=(const HdHomePlan&) = delete;

    PageId id() const override;

    PageFacts facts() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCount pinned() const noexcept override;
    bool remembers_focus() const noexcept override;
    infra::Tally refusals() const noexcept override;

private:
    class BrowseRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit BrowseRow(HdHomePlan& plan) noexcept : plan_(plan) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdHomePlan& plan_;
    };

    PageContext& ctx_;
    CoresEntry cores_;
    infra::Tally refusals_{};

    RecentLaunch launch_;
    std::vector<RecentRow> played_;
    bool has_any_ = false;
    BrowseRow browse_{*this};
    HdPushRow pair_;
    HdPushRow all_row_;
    HdGatedRow all_gate_{all_row_, has_any_};
    HdSeparatorRow separator_;
    HdPushRow settings_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
