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
#include "ui/device_faces.h"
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

HdHomeState::HdHomeState(const HdPlanInputs& in) : launch_(in) {
    TASTY_SEAT_BODY(HdHomeState);
}

HdHomePlan::HdHomePlan(const HdPlanInputs& in) : HdRowPlan<HdHomeState>(in) {
    TASTY_SEAT_BODY(HdHomePlan);
    const std::span<const app::recents::RecentGames::Record> records = in.at.menu.recent_games
                                                                           .records();
    state_.has_any_ = !records.empty();
    constexpr std::size_t kInlineRecent = 5;
    const std::size_t shown = std::min(kInlineRecent, records.size());

    for (std::size_t i = 0; i < shown; ++i)
        list_.add(std::make_unique<RecentRow<HdHomeState>>(records[i], app::hd::RowTier::Shelf))
            .notice = true;
    list_.add(std::make_unique<HdHomeState::SetupRow>()).notice = true;
    {
        HdRowList<HdHomeState>::Entry& all = list_.add(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = "All recent games",
                .page = PageId::HdRecentGames,
                .tier = app::hd::RowTier::Verb,
                .icon = app::hd::IconId::Recent
            })
        );
        all.gate = HdHomeState::Gate::HasAny;
        all.notice = true;
    }
    list_.add(std::make_unique<HdHomeState::BrowseRow>()).notice = true;
    list_
        .add(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = "Pair Bluetooth controller",
                .page = PageId::BtPair,
                .arg = PageArg{PairStart::AutoFirst},
                .tier = app::hd::RowTier::Verb,
                .icon = app::hd::IconId::Bluetooth
            })
        )
        .notice = true;
    list_.add(std::make_unique<HdSeparatorRow>()).notice = true;
    list_
        .add(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = "Settings",
                .page = PageId::HdSettings,
                .tier = app::hd::RowTier::Verb,
                .icon = app::hd::IconId::Settings
            })
        )
        .notice = true;
    state_.scan_roster_(in.at);
    if (!in.at.ctx.launches.script)
        state_.refusals_.add();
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
    return state_.refusals_.sum(state_.cores_.refusals()).sum(state_.launch_.refusals());
}

void HdHomeState::scan_roster_(PageCall& at) {
    TASTY_SEAT_BODY(HdHomeState);
    const app::input::DeviceRoster* roster = controller_roster(at.ctx);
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
        fresh_ = NewController{e->key, device_name_shown(at.ctx, *e)};
        return;
    }
}

Footnote HdHomePlan::row_footnote(RowIndex, const PageView& at) const {
    TASTY_SEAT_BODY(HdHomePlan);
    Footnote note{};
    if (FirstBootNotice::pending_in(at.ctx)) {
        (void)note.banner.assign(FirstBootNotice::kText);
    } else if (state_.fresh_) {

        constexpr std::size_t kNameRoom = decltype(note.banner)::kCapacity
            - kNewController.size()
            - kBannerJoin.size()
            - kSetUp.size();
        (void)note.banner.assign(kNewController);
        (void)note.banner.append(std::string_view{state_.fresh_->name}.substr(0, kNameRoom));
        (void)note.banner.append(kBannerJoin);
        (void)note.banner.append(kSetUp);
    }
    return note;
}

void HdHomePlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdHomePlan);
    state_.scan_roster_(at);
}

void HdHomePlan::on_focus_moved(PageCall& at) {
    TASTY_SEAT_BODY(HdHomePlan);
    FirstBootNotice::dismiss_in(at.ctx);
}

bool HdHomeState::SetupRow::shown(const HdHomeState& s, const RowView&) const {
    TASTY_SEAT_BODY(SetupRow);
    return s.fresh_.has_value();
}

app::hd::PageDescription::Row HdHomeState::SetupRow::describe(
    const HdHomeState&,
    const RowView&
) const {
    TASTY_SEAT_BODY(SetupRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Action;
    r.tier = app::hd::RowTier::Verb;
    r.icon = app::hd::IconId::Controller;
    (void)r.label.assign(kSetUp);
    return r;
}

Transition HdHomeState::SetupRow::select(HdHomeState& s, const RowCx&) {
    TASTY_SEAT_BODY(SetupRow);
    if (!s.fresh_)
        return Transition{};
    return Transition::push(PageId::HdDefineWizard, PageArg{s.fresh_->key});
}

app::hd::PageDescription::Row HdHomeState::BrowseRow::describe(
    const HdHomeState&,
    const RowView&
) const {
    TASTY_SEAT_BODY(BrowseRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Submenu;
    r.tier = app::hd::RowTier::Verb;
    r.icon = app::hd::IconId::Cores;
    (void)r.label.assign("Browse cores");
    return r;
}

Transition HdHomeState::BrowseRow::select(HdHomeState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(BrowseRow);
    return s.cores_.open(false, cx.at);
}

std::optional<Transition> HdHomePlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdHomePlan);
    return state_.cores_.answer(answer, at);
}

}
