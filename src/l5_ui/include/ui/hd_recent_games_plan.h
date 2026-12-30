// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/cores_entry.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/recent_row.h"
#include "svc/types.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdRecentGamesState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdRecentGamesState(const HdPlanInputs& in);
    HdRecentGamesState(const HdRecentGamesState&) = delete;
    HdRecentGamesState& operator=(const HdRecentGamesState&) = delete;

    class BrowseAction final : public IHdActionOf<HdRecentGamesState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Transition on_yes(HdRecentGamesState& s, PageCall& at) override;
    };

    const bool browse_shown_;
    CoresEntry cores_;
    RecentLaunch launch_;
    infra::Tally refusals_{};
};

class HdRecentGamesPlan final : public HdRowPlan<HdRecentGamesState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdRecentGamesPlan(const HdPlanInputs& in);
    HdRecentGamesPlan(const HdRecentGamesPlan&) = delete;
    HdRecentGamesPlan& operator=(const HdRecentGamesPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    RowCount pinned() const noexcept override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
};

}
