// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_home_plan.h"

#include <algorithm>
#include <cstddef>

#include "app/recents/recent_games.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "infra/tally.h"

namespace mister::ui {
namespace {

constexpr std::size_t kInlineRecent = 5;

}

HdHomePlan::HdHomePlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      launch_(in),
      pair_(
          HdPushRow::Spec{
              .label = "Pair Bluetooth controller",
              .page = PageId::BtPair,
              .arg = PageArg{PairStart::AutoFirst},
              .tier = app::hd::RowTier::Verb,
              .icon = app::hd::PageDescription::RowIcon::Bluetooth
          }
      ),
      all_row_(
          HdPushRow::Spec{
              .label = "All recent games",
              .page = PageId::HdRecentGames,
              .tier = app::hd::RowTier::Verb,
              .icon = app::hd::PageDescription::RowIcon::Recent
          }
      ),
      settings_(
          HdPushRow::Spec{
              .label = "Settings",
              .page = PageId::HdSettings,
              .tier = app::hd::RowTier::Verb,
              .icon = app::hd::PageDescription::RowIcon::Settings
          }
      ) {
    TASTY_SEAT_BODY(HdHomePlan);
    cores_.bind(ctx_);
    const std::span<const app::recents::RecentGames::Record> records = in.recent_games.records();
    has_any_ = !records.empty();
    const std::size_t shown = std::min(kInlineRecent, records.size());
    played_.reserve(shown);
    constexpr std::size_t kFixedRows = 5;
    refs_.reserve(shown + kFixedRows);
    for (std::size_t i = 0; i < shown; ++i) {
        played_.emplace_back(launch_, records[i], app::hd::RowTier::Shelf);
        refs_.emplace_back(played_.back());
    }
    refs_.emplace_back(all_gate_);
    refs_.emplace_back(browse_);
    refs_.emplace_back(pair_);
    refs_.emplace_back(separator_);
    refs_.emplace_back(settings_);
    if (!ctx_.launches.script)
        refusals_.add();
}

PageId HdHomePlan::id() const {
    TASTY_SEAT_BODY(HdHomePlan);
    return PageId::HdMenu;
}

PageFacts HdHomePlan::facts() const {
    TASTY_SEAT_BODY(HdHomePlan);
    PageFacts f{};
    f.allows_cfg_switch = true;
    f.front_page = true;
    return f;
}

std::string_view HdHomePlan::title() const {
    TASTY_SEAT_BODY(HdHomePlan);
    return "Home";
}

std::span<const std::reference_wrapper<IRow>> HdHomePlan::rows() const {
    TASTY_SEAT_BODY(HdHomePlan);
    return refs_;
}

RowCount HdHomePlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdHomePlan);
    return RowCount{1};
}

bool HdHomePlan::remembers_focus() const noexcept {
    TASTY_SEAT_BODY(HdHomePlan);
    return false;
}

infra::Tally HdHomePlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdHomePlan);
    return refusals_.sum(cores_.refusals()).sum(launch_.refusals());
}

app::hd::PageDescription::Row HdHomePlan::BrowseRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(BrowseRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Submenu;
    r.tier = app::hd::RowTier::Verb;
    r.icon = app::hd::PageDescription::RowIcon::Cores;
    (void)r.label.assign("Browse cores");
    return r;
}

Transition HdHomePlan::BrowseRow::select(const RowCx&) {
    TASTY_SEAT_BODY(BrowseRow);
    return plan_.cores_.open(plan_.ctx_, false);
}

}
