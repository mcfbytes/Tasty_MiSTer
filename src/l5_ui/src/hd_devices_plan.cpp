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

infra::OptRef<const app::input::RosterEntry> HdDevicesPlan::DeviceRow::entry_() const noexcept {
    const app::input::DeviceRoster* roster = controller_roster(plan_.ctx_);
    if (!roster)
        return {};
    const RowSpan<const std::optional<app::input::RosterEntry>> table{std::span{roster->entries}};
    const auto entry = table.find(at_);
    if (!entry || !*entry)
        return {};
    return infra::OptRef<const app::input::RosterEntry>{**entry};
}

bool HdDevicesPlan::DeviceRow::shown() const {
    TASTY_SEAT_BODY(DeviceRow);
    return entry_().has_value();
}

Row HdDevicesPlan::DeviceRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(DeviceRow);
    Row r{};
    r.kind = RowKind::Submenu;
    const infra::OptRef<const app::input::RosterEntry> e = entry_();
    if (!e)
        return r;
    (void)r.label.assign(device_name_shown(plan_.ctx_, *e));
    r.icon = device_kind_icon(e->kind);
    if (e->player)
        (void)r.value.assign(player_word(*e->player));
    const std::optional<infra::Percent> battery = device_battery(plan_.ctx_, *e);
    r.value_icon = battery ? battery_icon(battery) : device_bus_icon(e->bus);
    return r;
}

Transition HdDevicesPlan::DeviceRow::select(const RowCx&) {
    TASTY_SEAT_BODY(DeviceRow);
    const infra::OptRef<const app::input::RosterEntry> e = entry_();
    if (!e)
        return Transition{};
    return Transition::push(PageId::HdControllerDevice, PageArg{e->key});
}

HdDevicesPlan::HdDevicesPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm) {
    TASTY_SEAT_BODY(HdDevicesPlan);
    settle_();
    const auto add = [this](std::unique_ptr<IRow> row) {
        refs_.emplace_back(*row);
        owned_.push_back(std::move(row));
    };
    refs_.emplace_back(absent_gate_);
    refs_.emplace_back(none_gate_);
    for (const RowIndex at : ui::rows(RowCount::truncating(app::input::DeviceRoster::kMaxEntries)))
        add(std::make_unique<DeviceRow>(*this, at));

    add(std::make_unique<HdHeaderRow>(kDevicesHeading));
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != SettingGroup::ControllersDevices)
            continue;
        if (std::unique_ptr<IRow> row = settings_row_for(r))
            add(std::move(row));
    }
}

void HdDevicesPlan::settle_() noexcept {
    absent_ = !ctx_.controllers;
    const app::input::DeviceRoster* roster = controller_roster(ctx_);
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

std::span<const std::reference_wrapper<IRow>> HdDevicesPlan::rows() const {
    TASTY_SEAT_BODY(HdDevicesPlan);
    return refs_;
}

RowCx HdDevicesPlan::row_cx() const {
    TASTY_SEAT_BODY(HdDevicesPlan);
    return RowCx{.settings = infra::OptRef<ISettingHost>{host_}};
}

Footnote HdDevicesPlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(HdDevicesPlan);
    Footnote note = access_.footnote(focused);
    if (note.help.empty() && !focused.key() && !absent_ && !none_)
        (void)note.help.assign(kDeviceHelp);
    return note;
}

infra::Tally HdDevicesPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdDevicesPlan);
    return refusals_.sum(access_.refusals());
}

void HdDevicesPlan::refresh(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(HdDevicesPlan);
    settle_();
}

ConnectDemand HdDevicesPlan::connect_demand() const {
    TASTY_SEAT_BODY(HdDevicesPlan);
    return ConnectDemand::bluetooth(svc::connect::BtPageMode::Paired, PairStart::Pick);
}

ISettingHost::Shown HdDevicesPlan::shown(svc::SettingId id) const {
    TASTY_SEAT_BODY(HdDevicesPlan);
    return access_.shown(id);
}

void HdDevicesPlan::step(svc::SettingId id, CycleDir dir) {
    TASTY_SEAT_BODY(HdDevicesPlan);
    access_.step(id, dir);
}

Transition HdDevicesPlan::open(svc::SettingId id) {
    TASTY_SEAT_BODY(HdDevicesPlan);
    return access_.open(id);
}

void HdDevicesPlan::refuse() {
    TASTY_SEAT_BODY(HdDevicesPlan);
    refusals_.add();
}

void HdDevicesPlan::set(svc::SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(HdDevicesPlan);
    (void)access_.write(id, edit);
}

}
