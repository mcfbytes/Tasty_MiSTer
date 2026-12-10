// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_devices_plan.h"

#include <array>
#include <optional>
#include <span>
#include <utility>

#include "ui/connect_port.h"
#include "ui/controller_port.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_rows/hd_header_row.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"
#include "ui/privacy_mask.h"
#include "ui/row_cx.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/settings_plan.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;
using app::hd::IconId;
using app::input::DeviceBus;
using app::input::DeviceKind;

struct PlayerFace {
    svc::PlayerIndex player{};
    svc::SettingId lock = svc::SettingId::kCount;
    std::string_view word;
};

constexpr std::array<PlayerFace, svc::kMaxPlayers> kPlayerFaces{{
    {svc::kPlayers[0], svc::SettingId::Player1Controller, "Player 1"},
    {svc::kPlayers[1], svc::SettingId::Player2Controller, "Player 2"},
    {svc::kPlayers[2], svc::SettingId::Player3Controller, "Player 3"},
    {svc::kPlayers[3], svc::SettingId::Player4Controller, "Player 4"},
    {svc::kPlayers[4], svc::SettingId::Player5Controller, "Player 5"},
    {svc::kPlayers[5], svc::SettingId::Player6Controller, "Player 6"},
}};

std::optional<PlayerFace> face_of(svc::PlayerIndex player) noexcept {
    for (const PlayerFace& f : kPlayerFaces)
        if (f.player == player)
            return f;
    return std::nullopt;
}

constexpr infra::Percent kLevel1 = *infra::Percent::of(10);
constexpr infra::Percent kLevel2 = *infra::Percent::of(35);
constexpr infra::Percent kLevel3 = *infra::Percent::of(60);
constexpr infra::Percent kLevel4 = *infra::Percent::of(85);

constexpr std::string_view kDevicesHeading = "All devices";
constexpr std::string_view kDeviceHelp = "Select opens the device: test it, define it, lock it.";

}

const app::input::DeviceRoster* controller_roster(const PageContext& ctx) noexcept {
    return ctx.controllers ? ctx.controllers->roster() : nullptr;
}

IconId device_kind_icon(DeviceKind kind) noexcept {
    switch (kind) {
        case DeviceKind::Gamepad:
            return IconId::Controller;
        case DeviceKind::FightStick:
            return IconId::FightStick;
        case DeviceKind::Wheel:
            return IconId::Wheel;
        case DeviceKind::LightGun:
            return IconId::LightGun;
        case DeviceKind::Keyboard:
            return IconId::Keyboard;
        case DeviceKind::Mouse:
        case DeviceKind::Spinner:
            return IconId::Mouse;
        case DeviceKind::Other:
            break;
    }
    return IconId::Controller;
}

IconId device_bus_icon(DeviceBus bus) noexcept {
    switch (bus) {
        case DeviceBus::Usb:
            return IconId::Usb;
        case DeviceBus::Bluetooth:
            return IconId::Bluetooth;
        case DeviceBus::Other:
            break;
    }
    return IconId::None;
}

std::string_view device_kind_word(DeviceKind kind) noexcept {
    switch (kind) {
        case DeviceKind::Gamepad:
            return "Gamepad";
        case DeviceKind::FightStick:
            return "Arcade stick";
        case DeviceKind::Wheel:
            return "Wheel";
        case DeviceKind::LightGun:
            return "Light gun";
        case DeviceKind::Keyboard:
            return "Keyboard";
        case DeviceKind::Mouse:
            return "Mouse";
        case DeviceKind::Spinner:
            return "Spinner";
        case DeviceKind::Other:
            break;
    }
    return "Other device";
}

std::string_view device_bus_word(DeviceBus bus) noexcept {
    switch (bus) {
        case DeviceBus::Usb:
            return "USB";
        case DeviceBus::Bluetooth:
            return "Bluetooth";
        case DeviceBus::Other:
            break;
    }
    return "Other";
}

std::optional<infra::Percent> device_battery(
    const PageContext& ctx,
    const app::input::RosterEntry& entry
) {
    if (!entry.addr || !ctx.connect)
        return std::nullopt;
    const ConnectViews& views = ctx.connect->views();
    if (!views.devices)
        return std::nullopt;
    for (const auto& row : views.devices->rows) {
        if (!row)
            break;
        if (row->addr == *entry.addr)
            return row->battery;
    }
    return std::nullopt;
}

IconId battery_icon(std::optional<infra::Percent> level) noexcept {
    if (!level)
        return IconId::BatteryUnknown;
    if (*level < kLevel1)
        return IconId::Battery0;
    if (*level < kLevel2)
        return IconId::Battery1;
    if (*level < kLevel3)
        return IconId::Battery2;
    if (*level < kLevel4)
        return IconId::Battery3;
    return IconId::Battery4;
}

std::string device_name_shown(const PageContext& ctx, const app::input::RosterEntry& entry) {
    return device_name_shown(privacy_mask_of(ctx), entry);
}

std::string device_name_shown(const PrivacyMask& mask, const app::input::RosterEntry& entry) {
    const std::string_view name = entry.name.empty() ? device_kind_word(entry.kind)
                                                     : entry.name.view();
    if (entry.bus != DeviceBus::Bluetooth || entry.name.empty())
        return std::string(name);
    return mask.shown(PrivateKind::BtName, name, false);
}

std::string_view player_word(svc::PlayerIndex player) noexcept {
    const std::optional<PlayerFace> f = face_of(player);
    return f ? f->word : std::string_view{};
}

svc::SettingId player_lock_key(svc::PlayerIndex player) noexcept {
    const std::optional<PlayerFace> f = face_of(player);
    return f ? f->lock : svc::SettingId::kCount;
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
