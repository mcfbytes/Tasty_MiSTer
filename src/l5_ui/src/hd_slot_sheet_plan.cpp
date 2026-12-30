// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_slot_sheet_plan.h"

#include "app/event.h"
#include "app/info_sink.h"
#include "app/name_config.h"
#include "app/session_identity.h"
#include "infra/path_parts.h"
#include "ui/core_port.h"
#include "ui/hd_label.h"
#include "ui/hd_plan_inputs.h"
#include "ui/now_playing.h"
#include "ui/option_item.h"
#include "ui/page_context.h"
#include "ui/place_facts.h"
#include "infra/tally.h"

namespace mister::ui {
namespace {

constexpr std::string_view kNothing = "(none)";
constexpr std::string_view kLoaded = "Loaded";
constexpr std::string_view kMounted = "Mounted";
constexpr std::string_view kBootFile = "Boot file";

constexpr std::string_view kForgotten = "";

app::hd::PageDescription::Row row_of(
    std::string_view label,
    app::hd::PageDescription::RowKind kind
) {
    return app::hd::PageDescription::Row::of(kind, label);
}

}

HdSlotSheetState::HdSlotSheetState(const HdPlanInputs& in)
    : front_end_(in.front_end),
      focus_(in.arg.slot()),
      env_(in.env) {
    TASTY_SEAT_BODY(HdSlotSheetState);
}

HdSlotSheetPlan::HdSlotSheetPlan(const HdPlanInputs& in) : HdRowPlan<HdSlotSheetState>(in) {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    list_.add(std::make_unique<HdSlotSheetState::HeldRow>());
    list_.add(std::make_unique<HdSlotSheetState::ChooseRow>());
    list_.add(std::make_unique<HdSlotSheetState::RecentFilesRow>());
    list_.add(std::make_unique<HdSlotSheetState::EjectRow>());
    list_.add(std::make_unique<HdSlotSheetState::ForgetRow>());
    state_.walk_(in.at.menu.items, in.env, in.at);
    if (state_.slot_) {
        if (!in.at.ctx.launches.browser)
            state_.refusals_.add();
        if (!in.at.ctx.recents)
            state_.refusals_.add();
        if (state_.focus_->kind == proto::FileRowKind::Mount && !in.at.ctx.ui_requests)
            state_.refusals_.add();
    }
}

void HdSlotSheetState::walk_(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) {
    page0_.run(table, env, focus_ && !front_end_, PlaceFacts{}, at);
    env_ = SlotPickHost::Env{HdPage0Walk::page0_of(env)};
    slot_ = focus_ ? page0_.slot_row(*focus_) : infra::OptRef<const OptionItem>{};
    title_.clear();
    has_recent_ = false;
    if (!slot_)
        return;
    title_ = hd_label(slot_->label);
    if (picks_) {
        picks_->follow(env_);
    } else {
        picks_.emplace(env_, at.ctx.files);
    }
    has_recent_ = picks_->has_recents(*slot_, at.view());
}

bool HdSlotSheetState::ejectable_(const PageView& at) const {
    if (!slot_ || !focus_ || !env_.ejects(*focus_))
        return false;
    const std::optional<app::SlotHolding> held = held_(at);
    return (held && held->source != app::SlotSource::Empty)
        || !at.menu.now_playing.path_of(*focus_).empty();
}

std::optional<app::SlotHolding> HdSlotSheetState::held_(const PageView& at) const {
    if (!focus_)
        return std::nullopt;
    return at.ctx.core.holding(*focus_, env_.conf_gen);
}

Transition HdSlotSheetState::forget_(PageCall& at) {
    if (!focus_ || !at.ctx.names || !at.ctx.names->save_path(env_.file_stem, *focus_, kForgotten)) {
        refusals_.add();
        return Transition{};
    }
    if (at.ctx.info)
        at.ctx.info->info(app::InfoId::OptionCleared);
    return Transition::pop();
}

PageId HdSlotSheetPlan::id() const {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    return PageId::HdSlotSheet;
}

std::string_view HdSlotSheetPlan::title() const {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    return state_.title_;
}

infra::OptRef<IHdRewalk> HdSlotSheetPlan::rewalker() {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    return infra::OptRef<IHdRewalk>{static_cast<IHdRewalk&>(*this)};
}

void HdSlotSheetPlan::rewalk(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    state_.walk_(table, env, at);
}

infra::Tally HdSlotSheetPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    return state_.refusals_.sum(state_.picks_ ? state_.picks_->refusals() : infra::Tally{});
}

bool HdSlotSheetState::HeldRow::shown(const HdSlotSheetState& s, const RowView&) const {
    TASTY_SEAT_BODY(HeldRow);
    return s.slot_.has_value();
}

app::hd::PageDescription::Row HdSlotSheetState::HeldRow::describe(
    const HdSlotSheetState& s,
    const RowView& cx
) const {
    TASTY_SEAT_BODY(HeldRow);
    const std::optional<app::SlotHolding> held = s.held_(cx.at);
    const bool mount = s.focus_ && s.focus_->kind == proto::FileRowKind::Mount;
    const bool boot = held && held->source == app::SlotSource::Start;
    app::hd::PageDescription::Row r = row_of(
        boot ? kBootFile : (mount ? kMounted : kLoaded),
        app::hd::PageDescription::RowKind::ReadOut
    );
    if (held && held->source != app::SlotSource::Empty && !held->name.empty()) {
        (void)r.value.assign(held->name.view());
        return r;
    }
    const std::string_view path = s.focus_ ? cx.at.menu.now_playing.path_of(*s.focus_)
                                           : std::string_view{};
    (void)r.value.assign(path.empty() ? kNothing : infra::basename(path));
    return r;
}

Transition HdSlotSheetState::HeldRow::select(HdSlotSheetState&, const RowCx&) {
    TASTY_SEAT_BODY(HeldRow);
    return Transition{};
}

bool HdSlotSheetState::ChooseRow::shown(const HdSlotSheetState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(ChooseRow);
    return s.has_slot_() && cx.at.ctx.launches.browser.has_value();
}

app::hd::PageDescription::Row HdSlotSheetState::ChooseRow::describe(
    const HdSlotSheetState&,
    const RowView&
) const {
    TASTY_SEAT_BODY(ChooseRow);
    return row_of("Choose file", app::hd::PageDescription::RowKind::Submenu);
}

Transition HdSlotSheetState::ChooseRow::select(HdSlotSheetState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ChooseRow);
    if (!shown(s, cx.view()))
        return Transition{};
    return s.picks_->open(*s.slot_, SlotPickHost::Browse{.offer_recent = true}, cx.at);
}

bool HdSlotSheetState::RecentFilesRow::shown(const HdSlotSheetState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(RecentFilesRow);
    return s.has_slot_() && cx.at.ctx.recents.has_value() && s.has_recent_;
}

app::hd::PageDescription::Row HdSlotSheetState::RecentFilesRow::describe(
    const HdSlotSheetState&,
    const RowView&
) const {
    TASTY_SEAT_BODY(RecentFilesRow);
    return row_of("Recent files", app::hd::PageDescription::RowKind::Submenu);
}

Transition HdSlotSheetState::RecentFilesRow::select(HdSlotSheetState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(RecentFilesRow);
    if (!shown(s, cx.view()))
        return Transition{};
    return s.picks_->open_recents(*s.slot_, {}, cx.at);
}

bool HdSlotSheetState::EjectRow::shown(const HdSlotSheetState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(EjectRow);
    return s.has_slot_() && cx.at.ctx.ui_requests.has_value() && s.ejectable_(cx.at);
}

app::hd::PageDescription::Row HdSlotSheetState::EjectRow::describe(
    const HdSlotSheetState&,
    const RowView&
) const {
    TASTY_SEAT_BODY(EjectRow);
    return row_of("Eject", app::hd::PageDescription::RowKind::Action);
}

Transition HdSlotSheetState::EjectRow::select(HdSlotSheetState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(EjectRow);
    if (!shown(s, cx.view()))
        return Transition{};
    return s.picks_->eject(*s.slot_, cx.at);
}

bool HdSlotSheetState::ForgetRow::shown(const HdSlotSheetState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(ForgetRow);
    const std::optional<app::SlotHolding> held = s.held_(cx.at);
    return s.slot_.has_value() && held && held->remembered && cx.at.ctx.names.has_value();
}

app::hd::PageDescription::Row HdSlotSheetState::ForgetRow::describe(
    const HdSlotSheetState&,
    const RowView&
) const {
    TASTY_SEAT_BODY(ForgetRow);
    return row_of("Forget remembered file", app::hd::PageDescription::RowKind::Action);
}

Transition HdSlotSheetState::ForgetRow::select(HdSlotSheetState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ForgetRow);
    if (!shown(s, cx.view()))
        return Transition{};
    return s.forget_(cx.at);
}

std::optional<Transition> HdSlotSheetPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    return state_.picks_ ? state_.picks_->answer(answer, at) : std::nullopt;
}

}
