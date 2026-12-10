// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_home_plan.h"

#include <algorithm>
#include <cstddef>

#include "app/hd/icon_id.h"
#include "app/input/device_roster.h"
#include "app/recents/recent_games.h"
#include "app/recents/ui_write_lane.h"
#include "infra/tally.h"
#include "ui/first_boot_notice.h"
#include "ui/hd_devices_plan.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

constexpr std::string_view kNewController = "New controller: ";
constexpr std::string_view kSetUp = "Set up this controller";
constexpr std::string_view kBannerJoin = " - ";

constexpr bool wants_map(app::input::DeviceKind kind) noexcept {
    return kind == app::input::DeviceKind::Gamepad
        || kind == app::input::DeviceKind::FightStick
        || kind == app::input::DeviceKind::Wheel;
}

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
              .icon = app::hd::IconId::Bluetooth
          }
      ),
      all_row_(
          HdPushRow::Spec{
              .label = "All recent games",
              .page = PageId::HdRecentGames,
              .tier = app::hd::RowTier::Verb,
              .icon = app::hd::IconId::Recent
          }
      ),
      settings_(
          HdPushRow::Spec{
              .label = "Settings",
              .page = PageId::HdSettings,
              .tier = app::hd::RowTier::Verb,
              .icon = app::hd::IconId::Settings
          }
      ) {
    TASTY_SEAT_BODY(HdHomePlan);
    cores_.bind(ctx_);
    const std::span<const app::recents::RecentGames::Record> records = in.recent_games.records();
    has_any_ = !records.empty();

    constexpr std::size_t kInlineRecent = 5;
    const std::size_t shown = std::min(kInlineRecent, records.size());
    played_.reserve(shown);
    constexpr std::size_t kFixedRows = 6;
    std::vector<std::reference_wrapper<IRow>> raw;
    raw.reserve(shown + kFixedRows);
    for (std::size_t i = 0; i < shown; ++i) {
        played_.emplace_back(launch_, records[i], app::hd::RowTier::Shelf);
        raw.emplace_back(played_.back());
    }
    raw.emplace_back(setup_);
    raw.emplace_back(all_gate_);
    raw.emplace_back(browse_);
    raw.emplace_back(pair_);
    raw.emplace_back(separator_);
    raw.emplace_back(settings_);
    keyed_.reserve(raw.size());
    refs_.reserve(raw.size());
    for (const std::reference_wrapper<IRow>& row : raw) {
        keyed_.emplace_back(ctx_, row.get());
        refs_.emplace_back(keyed_.back());
    }
    scan_roster_();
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

void HdHomePlan::scan_roster_() {
    TASTY_SEAT_BODY(HdHomePlan);
    const app::input::DeviceRoster* roster = controller_roster(ctx_);
    if (!roster) {
        fresh_.reset();
        return;
    }
    if (fresh_) {
        const infra::OptRef<const app::input::RosterEntry> held = roster->find(fresh_->key);
        if (held && held->map == svc::MapOrigin::Default)
            return;
    }
    fresh_.reset();
    for (const std::optional<app::input::RosterEntry>& e : roster->entries) {
        if (!e)
            break;
        if (e->map != svc::MapOrigin::Default || !wants_map(e->kind))
            continue;
        fresh_ = NewController{e->key, device_name_shown(ctx_, *e)};
        return;
    }
}

Footnote HdHomePlan::footnote(const IRow&) const {
    TASTY_SEAT_BODY(HdHomePlan);
    Footnote note{};
    if (FirstBootNotice::pending_in(ctx_)) {
        (void)note.banner.assign(FirstBootNotice::kText);
    } else if (fresh_) {

        constexpr std::size_t kNameRoom = decltype(note.banner)::kCapacity
            - kNewController.size()
            - kBannerJoin.size()
            - kSetUp.size();
        (void)note.banner.assign(kNewController);
        (void)note.banner.append(std::string_view{fresh_->name}.substr(0, kNameRoom));
        (void)note.banner.append(kBannerJoin);
        (void)note.banner.append(kSetUp);
    }
    return note;
}

void HdHomePlan::refresh(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(HdHomePlan);
    scan_roster_();
}

void HdHomePlan::on_focus_moved() {
    TASTY_SEAT_BODY(HdHomePlan);
    FirstBootNotice::dismiss_in(ctx_);
}

bool HdHomePlan::SetupRow::shown() const {
    TASTY_SEAT_BODY(SetupRow);
    return plan_.fresh_.has_value();
}

app::hd::PageDescription::Row HdHomePlan::SetupRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(SetupRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Action;
    r.tier = app::hd::RowTier::Verb;
    r.icon = app::hd::IconId::Controller;
    (void)r.label.assign(kSetUp);
    return r;
}

Transition HdHomePlan::SetupRow::select(const RowCx&) {
    TASTY_SEAT_BODY(SetupRow);
    if (!plan_.fresh_)
        return Transition{};
    return Transition::push(PageId::HdDefineWizard, PageArg{plan_.fresh_->key});
}

app::hd::PageDescription::Row HdHomePlan::BrowseRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(BrowseRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Submenu;
    r.tier = app::hd::RowTier::Verb;
    r.icon = app::hd::IconId::Cores;
    (void)r.label.assign("Browse cores");
    return r;
}

Transition HdHomePlan::BrowseRow::select(const RowCx&) {
    TASTY_SEAT_BODY(BrowseRow);
    return plan_.cores_.open(plan_.ctx_, false);
}

}
