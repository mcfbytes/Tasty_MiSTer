// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_players_plan.h"

#include <array>
#include <utility>

#include "ui/controller_port.h"
#include "ui/hd_devices_plan.h"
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

Row HdPlayersPlan::HolderRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(HolderRow);
    Row r{};
    r.kind = RowKind::ReadOut;
    (void)r.label.assign(player_word(player_));
    r.icon = app::hd::IconId::PlayerChip;
    const app::input::DeviceRoster* roster = controller_roster(plan_.ctx_);
    const infra::OptRef<const app::input::RosterEntry> e = roster
        ? roster->holding(player_)
        : infra::OptRef<const app::input::RosterEntry>{};
    if (!e) {
        (void)r.value.assign(kFree);
        return r;
    }
    r.kind = RowKind::Submenu;
    (void)r.value.assign(device_name_shown(plan_.ctx_, *e));
    r.value_icon = device_kind_icon(e->kind);
    return r;
}

Transition HdPlayersPlan::HolderRow::select(const RowCx&) {
    TASTY_SEAT_BODY(HolderRow);
    const app::input::DeviceRoster* roster = controller_roster(plan_.ctx_);
    if (!roster)
        return Transition{};
    const infra::OptRef<const app::input::RosterEntry> e = roster->holding(player_);
    if (!e)
        return Transition{};
    return Transition::push(PageId::HdControllerDevice, PageArg{e->key});
}

Transition HdPlayersPlan::ResetAction::on_yes() {
    TASTY_SEAT_BODY(ResetAction);
    if (!plan_.ctx_.controllers) {
        plan_.refusals_.add();
        return Transition::pop();
    }
    plan_.ctx_.controllers->reset_players();
    return Transition::pop();
}

HdPlayersPlan::HdPlayersPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm),
      absent_(!in.ctx.controllers) {
    TASTY_SEAT_BODY(HdPlayersPlan);
    const auto add = [this](std::unique_ptr<IRow> row) {
        refs_.emplace_back(*row);
        owned_.push_back(std::move(row));
    };
    refs_.emplace_back(absent_gate_);
    for (const svc::PlayerIndex p : svc::kPlayers) {
        add(std::make_unique<HolderRow>(*this, p));
        add(std::make_unique<SettingRow>(player_lock_key(p)));
    }
    if (ctx_.controllers) {
        add(std::make_unique<HdAskRow>(HdAskRow::Spec{
            .label = kResetLabel,
            .body = kResetBody,
            .action = reset_action_,
            .confirm = ctx_.launches.confirm
        }));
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

std::span<const std::reference_wrapper<IRow>> HdPlayersPlan::rows() const {
    TASTY_SEAT_BODY(HdPlayersPlan);
    return refs_;
}

RowCx HdPlayersPlan::row_cx() const {
    TASTY_SEAT_BODY(HdPlayersPlan);
    return RowCx{.settings = infra::OptRef<ISettingHost>{host_}};
}

Footnote HdPlayersPlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(HdPlayersPlan);
    Footnote note = access_.footnote(focused);
    if (note.help.empty() && !focused.key())
        (void)note.help.assign(kHolderHelp);
    return note;
}

infra::Tally HdPlayersPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdPlayersPlan);
    return refusals_.sum(access_.refusals());
}

void HdPlayersPlan::refresh(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(HdPlayersPlan);
    absent_ = !ctx_.controllers;
}

ISettingHost::Shown HdPlayersPlan::shown(svc::SettingId id) const {
    TASTY_SEAT_BODY(HdPlayersPlan);
    return access_.shown(id);
}

void HdPlayersPlan::step(svc::SettingId id, CycleDir dir) {
    TASTY_SEAT_BODY(HdPlayersPlan);
    access_.step(id, dir);
}

Transition HdPlayersPlan::open(svc::SettingId id) {
    TASTY_SEAT_BODY(HdPlayersPlan);
    return access_.open(id);
}

void HdPlayersPlan::refuse() {
    TASTY_SEAT_BODY(HdPlayersPlan);
    refusals_.add();
}

void HdPlayersPlan::set(svc::SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(HdPlayersPlan);
    (void)access_.write(id, edit);
}

}
