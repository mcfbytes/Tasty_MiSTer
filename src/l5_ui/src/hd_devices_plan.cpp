// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_devices_plan.h"

#include <array>
#include <optional>
#include <span>
#include <utility>

#include "infra/percent.h"
#include "ui/connect_port.h"
#include "ui/controller_port.h"
#include "ui/device_faces.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_rows/hd_header_row.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"
#include "ui/row_cx.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/settings_plan.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kDevicesHeading = "All devices";
constexpr std::string_view kDeviceHelp = "Select opens the device: test it, define it, lock it.";

}

infra::OptRef<const app::input::RosterEntry> HdDevicesPlan::DeviceRow::entry_(
    const PageView& at
) const noexcept {
    const app::input::DeviceRoster* roster = controller_roster(at.ctx);
    if (!roster)
        return {};
    const RowSpan<const std::optional<app::input::RosterEntry>> table{std::span{roster->entries}};
    const auto entry = table.find(at_);
    if (!entry || !*entry)
        return {};
    return infra::OptRef<const app::input::RosterEntry>{**entry};
}

bool HdDevicesPlan::DeviceRow::shown(const RowView& cx) const {
    TASTY_SEAT_BODY(DeviceRow);
    return entry_(cx.at).has_value();
}

Row HdDevicesPlan::DeviceRow::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(DeviceRow);
    Row r{};
    r.kind = RowKind::Submenu;
    const infra::OptRef<const app::input::RosterEntry> e = entry_(cx.at);
    if (!e)
        return r;
    (void)r.label.assign(device_name_shown(cx.at.ctx, *e));
    r.icon = device_kind_icon(e->kind);
    if (e->player)
        (void)r.value.assign(player_word(*e->player));
    const std::optional<infra::Percent> battery = device_battery(cx.at.ctx, *e);
    r.value_icon = battery ? battery_icon(battery) : device_bus_icon(e->bus);
    return r;
}

Transition HdDevicesPlan::DeviceRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(DeviceRow);
    const infra::OptRef<const app::input::RosterEntry> e = entry_(cx.at.view());
    if (!e)
        return Transition{};
    return Transition::push(PageId::HdControllerDevice, PageArg{e->key});
}

HdDevicesState::HdDevicesState(const HdPlanInputs& in) {
    TASTY_SEAT_BODY(HdDevicesState);
    settle_(in.at);
}

HdDevicesPlan::HdDevicesPlan(const HdPlanInputs& in) : HdRowPlan<HdDevicesState>(in) {
    TASTY_SEAT_BODY(HdDevicesPlan);
    list_.add(
             std::make_unique<HdValueRow>(HdValueRow::Spec{.label = "Not available", .value = {}})
    ).gate = HdDevicesState::Gate::Absent;
    list_
        .add(std::make_unique<HdValueRow>(HdValueRow::Spec{.label = "No controllers", .value = {}}))
        .gate = HdDevicesState::Gate::NoneFound;
    for (const RowIndex at : ui::rows(RowCount::truncating(app::input::DeviceRoster::kMaxEntries)))
        list_.add(std::make_unique<DeviceRow>(at));
    list_.add(std::make_unique<HdHeaderRow>(kDevicesHeading));
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != SettingGroup::ControllersDevices)
            continue;
        if (std::unique_ptr<IRow> row = settings_row_for(r))
            list_.add(std::move(row));
    }
}

void HdDevicesState::settle_(PageCall& at) noexcept {
    absent_ = !at.ctx.controllers;
    const app::input::DeviceRoster* roster = controller_roster(at.ctx);
    none_ = !absent_ && (!roster || roster->listed().empty());
}

PageId HdDevicesPlan::id() const {
    TASTY_SEAT_BODY(HdDevicesPlan);
    return PageId::HdControllerDevices;
}

std::string_view HdDevicesPlan::title() const {
    TASTY_SEAT_BODY(HdDevicesPlan);
    return group_info(SettingGroup::ControllersDevices).title;
}

Footnote HdDevicesPlan::row_footnote(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdDevicesPlan);
    const std::optional<RowKey> key = row_key(i);
    Footnote note = state_.access_.footnote(key, at);
    if (note.help.empty() && !key && !state_.absent_ && !state_.none_)
        (void)note.help.assign(kDeviceHelp);
    return note;
}

infra::Tally HdDevicesPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdDevicesPlan);
    return state_.refusals_.sum(state_.access_.refusals());
}

void HdDevicesPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdDevicesPlan);
    state_.settle_(at);
}

ConnectDemand HdDevicesPlan::connect_demand() const {
    TASTY_SEAT_BODY(HdDevicesPlan);
    return ConnectDemand::bluetooth(svc::connect::BtPageMode::Paired, PairStart::Pick);
}

ISettingHost::Shown HdDevicesState::shown(svc::SettingId id, const PageView& at) const {
    TASTY_SEAT_BODY(HdDevicesState);
    return access_.shown(id, at);
}

void HdDevicesState::step(svc::SettingId id, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(HdDevicesState);
    access_.step(id, dir, at);
}

Transition HdDevicesState::open(svc::SettingId id, PageCall& at) {
    TASTY_SEAT_BODY(HdDevicesState);
    return access_.open(id, at);
}

void HdDevicesState::refuse() {
    TASTY_SEAT_BODY(HdDevicesState);
    refusals_.add();
}

void HdDevicesState::set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) {
    TASTY_SEAT_BODY(HdDevicesState);
    (void)access_.write(id, edit, at);
}

std::optional<Transition> HdDevicesPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdDevicesPlan);
    return state_.access_.answer(answer, at);
}

}
