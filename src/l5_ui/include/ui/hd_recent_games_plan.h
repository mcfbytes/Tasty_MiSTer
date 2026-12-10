// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/cores_entry.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/recent_row.h"
#include "svc/types.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdRecentGamesPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdRecentGamesPlan(const HdPlanInputs& in);
    HdRecentGamesPlan(const HdRecentGamesPlan&) = delete;
    HdRecentGamesPlan& operator=(const HdRecentGamesPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCount pinned() const noexcept override;
    infra::Tally refusals() const noexcept override;

private:
    class BrowseAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit BrowseAction(HdRecentGamesPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        HdRecentGamesPlan& plan_;
    };

    PageContext& ctx_;

    const bool browse_shown_;
    CoresEntry cores_;
    RecentLaunch launch_;
    std::vector<RecentRow> rows_;
    BrowseAction browse_action_{*this};
    HdAskRow browse_;
    std::vector<std::reference_wrapper<IRow>> refs_;
    infra::Tally refusals_{};
};

}
