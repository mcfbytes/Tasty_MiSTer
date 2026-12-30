// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/opt_ref.h"
#include "ui/hd_rows/hd_ask_of.h"
#include "ui/hd_recent_games_plan.h"

#include <array>

#include "app/recents/recent_games.h"
#include "infra/tally.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

constexpr std::array<std::string_view, 2> kBrowseBody{
    "Close the game and",
    "choose another core?",
};

}

HdRecentGamesState::HdRecentGamesState(const HdPlanInputs& in)
    : browse_shown_(!in.front_end && in.at.ctx.launches.browser && in.at.ctx.storage),
      launch_(in) {
    TASTY_SEAT_BODY(HdRecentGamesState);
}

HdRecentGamesPlan::HdRecentGamesPlan(const HdPlanInputs& in) : HdRowPlan<HdRecentGamesState>(in) {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    for (const app::recents::RecentGames::Record& r : in.at.menu.recent_games.records())
        list_.add(std::make_unique<RecentRow<HdRecentGamesState>>(r));
    if (state_.browse_shown_) {
        list_.add(
            std::make_unique<HdAskOf<HdRecentGamesState, HdRecentGamesState::BrowseAction>>(
                HdAskRow::Spec{
                    .label = "Browse cores",
                    .body = kBrowseBody,
                    .offered = in.at.ctx.launches.confirm.has_value(),
                    .tier = app::hd::RowTier::Verb
                }
            )
        );
    }
    state_.refusals_ = in.at.menu.recent_games.hidden();
}

PageId HdRecentGamesPlan::id() const {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    return PageId::HdRecentGames;
}

std::string_view HdRecentGamesPlan::title() const {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    return "Recent games";
}

RowCount HdRecentGamesPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    return state_.browse_shown_ ? RowCount{1} : RowCount{};
}

infra::Tally HdRecentGamesPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    return state_.refusals_.sum(state_.launch_.refusals()).sum(state_.cores_.refusals());
}

Transition HdRecentGamesState::BrowseAction::on_yes(HdRecentGamesState& s, PageCall& at) {
    TASTY_SEAT_BODY(BrowseAction);
    const Transition open = s.cores_.open(false, at);
    if (const infra::OptRef<const Transition::Push> push = open.as_push()) {
        return Transition::replace(push->page, push->arg);
    }
    return open.kind() == Transition::Kind::Stay ? Transition::pop() : open;
}

std::optional<Transition> HdRecentGamesPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    if (const std::optional<Transition> said = state_.cores_.answer(answer, at))
        return said;
    return state_.launch_.answer(answer, at);
}

}
