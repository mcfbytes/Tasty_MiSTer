// SPDX-License-Identifier: GPL-3.0-or-later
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

HdRecentGamesPlan::HdRecentGamesPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      browse_shown_(!in.front_end && in.ctx.launches.browser && in.ctx.storage),
      launch_(in),
      browse_(
          HdAskRow::Spec{
              .label = "Browse cores",
              .body = kBrowseBody,
              .action = browse_action_,
              .confirm = in.ctx.launches.confirm,
              .tier = app::hd::RowTier::Verb
          }
      ) {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    cores_.bind(ctx_);
    const std::span<const app::recents::RecentGames::Record> records = in.recent_games.records();
    rows_.reserve(records.size());
    refs_.reserve(records.size() + 1);
    for (const app::recents::RecentGames::Record& r : records) {
        rows_.emplace_back(launch_, r);
        refs_.emplace_back(rows_.back());
    }

    if (browse_shown_)
        refs_.emplace_back(browse_);

    refusals_ = in.recent_games.hidden();
}

PageId HdRecentGamesPlan::id() const {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    return PageId::HdRecentGames;
}

std::string_view HdRecentGamesPlan::title() const {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    return "Recent games";
}

std::span<const std::reference_wrapper<IRow>> HdRecentGamesPlan::rows() const {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    return refs_;
}

RowCount HdRecentGamesPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    return browse_shown_ ? RowCount{1} : RowCount{};
}

infra::Tally HdRecentGamesPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdRecentGamesPlan);
    return refusals_.sum(launch_.refusals()).sum(cores_.refusals());
}

Transition HdRecentGamesPlan::BrowseAction::on_yes() {
    TASTY_SEAT_BODY(BrowseAction);
    const Transition open = plan_.cores_.open(plan_.ctx_, false);
    if (const infra::OptRef<const Transition::Push> push = open.as_push()) {
        return Transition::replace(push->page, push->arg);
    }
    return open.kind() == Transition::Kind::Stay ? Transition::pop() : open;
}

}
