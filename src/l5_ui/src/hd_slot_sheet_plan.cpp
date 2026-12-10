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
    app::hd::PageDescription::Row r{};
    r.kind = kind;
    (void)r.label.assign(label);
    return r;
}

}

HdSlotSheetPlan::HdSlotSheetPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      now_playing_(in.now_playing),
      verbs_(in.verbs),
      front_end_(in.front_end),
      focus_(in.arg.slot()),
      env_(in.env) {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    walk_(in.items, in.env);

    if (slot_) {
        if (!ctx_.launches.browser)
            refusals_.add();
        if (!ctx_.recents)
            refusals_.add();
        if (focus_->kind == proto::FileRowKind::Mount && !ctx_.ui_requests)
            refusals_.add();
    }
}

void HdSlotSheetPlan::walk_(const proto::ItemTable& table, const BuildEnv& env) {
    page0_.run(table, env, focus_ && !front_end_, verbs_);
    env_ = SlotPickHost::Env{HdPage0Walk::page0_of(env)};
    slot_ = focus_ ? page0_.slot_row(*focus_) : infra::OptRef<const OptionItem>{};
    title_.clear();
    has_recent_ = false;
    if (!slot_)
        return;
    title_ = hd_label(slot_->label);
    if (!picks_) {
        picks_.emplace(
            env_,
            SlotPickHost::Borrows{
                .asks = ctx_.ui_requests,
                .browser = ctx_.launches.browser,
                .recents = ctx_.recents,
                .names = ctx_.names,
                .info = ctx_.info,
                .files = ctx_.files,
                .starts = ctx_.slot_starts
            }
        );
    }
    has_recent_ = picks_->has_recents(*slot_);
}

bool HdSlotSheetPlan::ejectable_() const {
    if (!slot_ || !focus_ || focus_->kind != proto::FileRowKind::Mount)
        return false;
    const std::optional<app::SlotHolding> held = held_();
    return (held && held->source != app::SlotSource::Empty)
        || !now_playing_.path_of(*focus_).empty();
}

std::optional<app::SlotHolding> HdSlotSheetPlan::held_() const {
    if (!focus_ || !ctx_.core)
        return std::nullopt;
    return ctx_.core->holding(*focus_, env_.conf_gen);
}

Transition HdSlotSheetPlan::forget_() {
    if (!focus_ || !ctx_.names || !ctx_.names->save_path(env_.file_stem, *focus_, kForgotten)) {
        refusals_.add();
        return Transition{};
    }
    if (ctx_.info)
        ctx_.info->info(app::InfoId::OptionCleared);
    return Transition::pop();
}

PageId HdSlotSheetPlan::id() const {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    return PageId::HdSlotSheet;
}

std::string_view HdSlotSheetPlan::title() const {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    return title_;
}

std::span<const std::reference_wrapper<IRow>> HdSlotSheetPlan::rows() const {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    return refs_;
}

infra::OptRef<IHdRewalk> HdSlotSheetPlan::rewalker() {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    return infra::OptRef<IHdRewalk>{static_cast<IHdRewalk&>(*this)};
}

void HdSlotSheetPlan::rewalk(const proto::ItemTable& table, const BuildEnv& env) {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    walk_(table, env);
}

infra::Tally HdSlotSheetPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    return refusals_.sum(picks_ ? picks_->refusals() : infra::Tally{});
}

std::uint32_t HdSlotSheetPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdSlotSheetPlan);
    return picks_ ? picks_->commands_published() : 0u;
}

bool HdSlotSheetPlan::HeldRow::shown() const {
    TASTY_SEAT_BODY(HeldRow);
    return plan_.slot_.has_value();
}

app::hd::PageDescription::Row HdSlotSheetPlan::HeldRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(HeldRow);
    const std::optional<app::SlotHolding> held = plan_.held_();
    const bool mount = plan_.focus_ && plan_.focus_->kind == proto::FileRowKind::Mount;
    const bool boot = held && held->source == app::SlotSource::Start;
    app::hd::PageDescription::Row r = row_of(
        boot ? kBootFile : (mount ? kMounted : kLoaded),
        app::hd::PageDescription::RowKind::ReadOut
    );
    if (held && held->source != app::SlotSource::Empty && !held->name.empty()) {
        (void)r.value.assign(held->name.view());
        return r;
    }
    const std::string_view path = plan_.focus_ ? plan_.now_playing_.path_of(*plan_.focus_)
                                               : std::string_view{};
    (void)r.value.assign(path.empty() ? kNothing : infra::basename(path));
    return r;
}

Transition HdSlotSheetPlan::HeldRow::select(const RowCx&) {
    TASTY_SEAT_BODY(HeldRow);
    return Transition{};
}

bool HdSlotSheetPlan::ChooseRow::shown() const {
    TASTY_SEAT_BODY(ChooseRow);
    return plan_.has_slot_() && plan_.ctx_.launches.browser.has_value();
}

app::hd::PageDescription::Row HdSlotSheetPlan::ChooseRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ChooseRow);
    return row_of("Choose file", app::hd::PageDescription::RowKind::Submenu);
}

Transition HdSlotSheetPlan::ChooseRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ChooseRow);
    if (!shown())
        return Transition{};
    return plan_.picks_->open(*plan_.slot_, true);
}

bool HdSlotSheetPlan::RecentFilesRow::shown() const {
    TASTY_SEAT_BODY(RecentFilesRow);
    return plan_.has_slot_() && plan_.ctx_.recents.has_value() && plan_.has_recent_;
}

app::hd::PageDescription::Row HdSlotSheetPlan::RecentFilesRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(RecentFilesRow);
    return row_of("Recent files", app::hd::PageDescription::RowKind::Submenu);
}

Transition HdSlotSheetPlan::RecentFilesRow::select(const RowCx&) {
    TASTY_SEAT_BODY(RecentFilesRow);
    if (!shown())
        return Transition{};
    return plan_.picks_->open_recents(*plan_.slot_);
}

bool HdSlotSheetPlan::EjectRow::shown() const {
    TASTY_SEAT_BODY(EjectRow);
    return plan_.has_slot_() && plan_.ctx_.ui_requests.has_value() && plan_.ejectable_();
}

app::hd::PageDescription::Row HdSlotSheetPlan::EjectRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(EjectRow);
    return row_of("Eject", app::hd::PageDescription::RowKind::Action);
}

Transition HdSlotSheetPlan::EjectRow::select(const RowCx&) {
    TASTY_SEAT_BODY(EjectRow);
    if (!shown())
        return Transition{};
    return plan_.picks_->eject(*plan_.slot_);
}

bool HdSlotSheetPlan::ForgetRow::shown() const {
    TASTY_SEAT_BODY(ForgetRow);
    const std::optional<app::SlotHolding> held = plan_.held_();
    return plan_.slot_.has_value() && held && held->remembered && plan_.ctx_.names.has_value();
}

app::hd::PageDescription::Row HdSlotSheetPlan::ForgetRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ForgetRow);
    return row_of("Forget remembered file", app::hd::PageDescription::RowKind::Action);
}

Transition HdSlotSheetPlan::ForgetRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ForgetRow);
    if (!shown())
        return Transition{};
    return plan_.forget_();
}

}
