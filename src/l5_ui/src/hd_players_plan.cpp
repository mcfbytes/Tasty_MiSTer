// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/opt_ref.h"
#include "ui/hd_rows/hd_ask_of.h"
#include "ui/hd_players_plan.h"

#include <array>
#include <utility>

#include "ui/controller_port.h"
#include "ui/device_faces.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"
#include "ui/row_cx.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_row.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kFree = "Free";
constexpr std::string_view kResetLabel = "Reset player order";
constexpr std::array<std::string_view, 1> kResetBody{
    "Every player slot is freed until its next press."
};
constexpr std::string_view kHolderHelp = "The device holding this player now; Select opens it.";

}

Row HdPlayersPlan::HolderRow::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(HolderRow);
    Row r{};
    r.kind = RowKind::ReadOut;
    (void)r.label.assign(player_word(player_));
    r.icon = app::hd::IconId::PlayerChip;
    const app::input::DeviceRoster* roster = controller_roster(cx.at.ctx);
    const infra::OptRef<const app::input::RosterEntry> e = roster
        ? roster->holding(player_)
        : infra::OptRef<const app::input::RosterEntry>{};
    if (!e) {
        (void)r.value.assign(kFree);
        return r;
    }
    r.kind = RowKind::Submenu;
    (void)r.value.assign(device_name_shown(cx.at.ctx, *e));
    r.value_icon = device_kind_icon(e->kind);
    return r;
}

Transition HdPlayersPlan::HolderRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(HolderRow);
    const app::input::DeviceRoster* roster = controller_roster(cx.at.ctx);
    if (!roster)
        return Transition{};
    const infra::OptRef<const app::input::RosterEntry> e = roster->holding(player_);
    if (!e)
        return Transition{};
    return Transition::push(PageId::HdControllerDevice, PageArg{e->key});
}

Transition HdPlayersState::ResetAction::on_yes(HdPlayersState& s, PageCall& at) {
    TASTY_SEAT_BODY(ResetAction);
    if (!at.ctx.controllers) {
        s.refusals_.add();
        return Transition::pop();
    }
    at.ctx.controllers->reset_players();
    return Transition::pop();
}

HdPlayersState::HdPlayersState(const HdPlanInputs& in) : absent_(!in.at.ctx.controllers) {
    TASTY_SEAT_BODY(HdPlayersState);
}

HdPlayersPlan::HdPlayersPlan(const HdPlanInputs& in) : HdRowPlan<HdPlayersState>(in) {
    TASTY_SEAT_BODY(HdPlayersPlan);
    list_.add(
             std::make_unique<HdValueRow>(HdValueRow::Spec{.label = "Not available", .value = {}})
    ).gate = HdPlayersState::Gate::Absent;
    for (const svc::PlayerIndex p : svc::kPlayers) {
        list_.add(std::make_unique<HolderRow>(p));
        list_.add(std::make_unique<SettingRow>(player_lock_key(p)));
    }
    if (in.at.ctx.controllers) {
        list_.add(
            std::make_unique<HdAskOf<HdPlayersState, HdPlayersState::ResetAction>>(HdAskRow::Spec{
                .label = kResetLabel,
                .body = kResetBody,
                .offered = in.at.ctx.launches.confirm.has_value()
            })
        );
    }
}

PageId HdPlayersPlan::id() const {
    TASTY_SEAT_BODY(HdPlayersPlan);
    return PageId::HdControllerPlayers;
}

std::string_view HdPlayersPlan::title() const {
    TASTY_SEAT_BODY(HdPlayersPlan);
    return group_info(SettingGroup::ControllersPlayers).title;
}

Footnote HdPlayersPlan::row_footnote(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdPlayersPlan);
    const std::optional<RowKey> key = row_key(i);
    Footnote note = state_.access_.footnote(key, at);
    if (note.help.empty() && !key)
        (void)note.help.assign(kHolderHelp);
    return note;
}

infra::Tally HdPlayersPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdPlayersPlan);
    return state_.refusals_.sum(state_.access_.refusals());
}

void HdPlayersPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdPlayersPlan);
    state_.absent_ = !at.ctx.controllers;
}

ISettingHost::Shown HdPlayersState::shown(svc::SettingId id, const PageView& at) const {
    TASTY_SEAT_BODY(HdPlayersState);
    return access_.shown(id, at);
}

void HdPlayersState::step(svc::SettingId id, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(HdPlayersState);
    access_.step(id, dir, at);
}

Transition HdPlayersState::open(svc::SettingId id, PageCall& at) {
    TASTY_SEAT_BODY(HdPlayersState);
    return access_.open(id, at);
}

void HdPlayersState::refuse() {
    TASTY_SEAT_BODY(HdPlayersState);
    refusals_.add();
}

void HdPlayersState::set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) {
    TASTY_SEAT_BODY(HdPlayersState);
    (void)access_.write(id, edit, at);
}

std::optional<Transition> HdPlayersPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdPlayersPlan);
    return state_.access_.answer(answer, at);
}

}
