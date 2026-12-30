// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/bluetooth_plan.h"

#include <array>
#include <optional>
#include <string>

#include "infra/message_sum.h"
#include "svc/connect/bt_page_mode.h"
#include "svc/connect/connect_request.h"
#include "ui/connect_text.h"
#include "ui/device_faces.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "ui/privacy_mask.h"
#include "ui/row_cx.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/settings_plan.h"
#include "ui/slot_range.h"

namespace mister::ui {
namespace {

using RowKind = app::hd::PageDescription::RowKind;
using Request = svc::connect::ConnectRequest;

enum class Slot : std::uint8_t { Status, Name, Address, Powered, Pair, Paired, Count };

constexpr SlotRange kDevices = SlotRange::after_named<Slot>(
    RowCount::truncating(svc::connect::BtDeviceView::kRows)
);
enum class Pinned : std::uint8_t { Reset, RemoveAll, Count };
constexpr SlotRange kPinned = SlotRange::after(kDevices, named_rows<Pinned>());
constexpr std::array<Pinned, 2> kPinnedOrder{Pinned::Reset, Pinned::RemoveAll};
static_assert(kPinnedOrder.size() == infra::ordinal(Pinned::Count));

constexpr std::array<std::string_view, 2> kYesNo{"Yes", "No"};
constexpr std::array<std::string_view, 1> kRemoveBody{"Every paired controller is forgotten."};
constexpr RowIndex kOnNo = RowIndex::truncating(1);
constexpr RowIndex kYes = RowIndex::truncating(0);
constexpr std::string_view kNone = "-";
constexpr std::string_view kGap = " ";

bool has_paired(const ConnectViews& views) {
    if (!views.devices)
        return false;
    for (const auto& row : views.devices->rows) {
        if (!row)
            break;
        if (row->paired)
            return true;
    }
    return false;
}

Pinned pinned_of(SlotId slot) {
    const std::optional<std::size_t> at = kPinned.subscript_of(slot);
    return at ? kPinnedOrder[*at] : Pinned::Count;
}

}

BluetoothPlan::BluetoothPlan(const HdPlanInputs&) : ConnectSlotPlan(kPinned.total()) {
    TASTY_SEAT_BODY(BluetoothPlan);
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != SettingGroup::ControllersBluetooth)
            continue;
        if (std::unique_ptr<IRow> row = settings_row_for(r))
            settings_.push_back(std::move(row));
    }
    insert_settings(kPinned.first(), RowCount::truncating(settings_.size()));
}

infra::OptRef<IRow> BluetoothPlan::setting_row_(RowIndex at) const {
    TASTY_SEAT_BODY(BluetoothPlan);
    const auto row = RowSpan<const std::unique_ptr<IRow>>{settings_}.find(at);
    return row ? infra::OptRef<IRow>{**row} : infra::OptRef<IRow>{};
}

RowView BluetoothPlan::setting_view_(const PageView& at) const {
    TASTY_SEAT_BODY(BluetoothPlan);
    return RowView{.at = at, .settings = infra::OptRef<const ISettingHost>{host_}};
}

RowCx BluetoothPlan::setting_cx_(PageCall& at) {
    TASTY_SEAT_BODY(BluetoothPlan);
    return RowCx{.at = at, .settings = infra::OptRef<ISettingHost>{host_}};
}

PageId BluetoothPlan::id() const {
    TASTY_SEAT_BODY(BluetoothPlan);
    return PageId::Bluetooth;
}

std::string_view BluetoothPlan::title() const {
    TASTY_SEAT_BODY(BluetoothPlan);
    return "Bluetooth";
}

RowCount BluetoothPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(BluetoothPlan);
    return named_rows<Pinned>();
}

ConnectDemand BluetoothPlan::connect_demand() const {
    TASTY_SEAT_BODY(BluetoothPlan);
    return ConnectDemand::bluetooth(svc::connect::BtPageMode::Paired, PairStart::Pick);
}

bool BluetoothPlan::slot_shown(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(BluetoothPlan);
    if (slot.is(Slot::Paired))
        return has_paired(views(at));
    if (kDevices.contains(slot))
        return device_at(views(at), kDevices, slot).has_value();
    return true;
}

app::hd::PageDescription::Row BluetoothPlan::slot_describe(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(BluetoothPlan);
    const std::optional<svc::connect::BtView>& bt = views(at).bt;
    if (const auto device = device_at(views(at), kDevices, slot)) {
        const std::size_t index = *kDevices.subscript_of(slot);
        const bool named = !device->name.empty();
        const std::string shown = privacy_mask_of(at.ctx).shown(
            named ? PrivateKind::BtName : PrivateKind::BtAddress,
            named ? device->name.view() : device->addr.format().view(),
            device_revealed_[index]
        );
        ConnectCell value{};
        (void)value.assign(device->connected ? "Connected" : "Not connected");
        if (device->battery) {
            (void)value.append(kGap);
            (void)value.append(device->battery->text().view());
            (void)value.append("%");
        }
        app::hd::PageDescription::Row row = connect_row(RowKind::Value, shown, value.view());
        row.icon = device->connected ? app::hd::IconId::BtConnected : app::hd::IconId::Bluetooth;

        if (device->battery)
            row.value_icon = battery_icon(device->battery);
        return row;
    }
    switch (slot.named<Slot>()) {
        case Slot::Status: {
            app::hd::PageDescription::Row row = connect_row(
                RowKind::Value,
                "Adapter state",
                bt_cell(bt).view()
            );
            row.value_icon = bt_icon(views(at));
            return row;
        }
        case Slot::Name:
            if (!bt || !bt->adapter_name)
                return connect_row(RowKind::Value, "Adapter name", kNone);
            return connect_row(
                RowKind::Value,
                "Adapter name",
                privacy_mask_of(at.ctx)
                    .shown(PrivateKind::BtName, bt->adapter_name->view(), name_revealed_)
            );
        case Slot::Address:
            if (!bt || !bt->adapter_addr)
                return connect_row(RowKind::Value, "Adapter address", kNone);
            return connect_row(
                RowKind::Value,
                "Adapter address",
                privacy_mask_of(at.ctx).shown(
                    PrivateKind::BtAddress,
                    bt->adapter_addr->format().view(),
                    address_revealed_
                )
            );
        case Slot::Powered:
            return connect_row(
                RowKind::Value,
                "Powered",
                bt ? (bt->powered ? "On" : "Off") : kNone
            );
        case Slot::Pair:
            return connect_row(RowKind::Submenu, "Pair a controller");
        case Slot::Paired:
            return connect_row(RowKind::Submenu, "Paired controllers");
        case Slot::Count:
            break;
    }
    if (pinned_of(slot) == Pinned::Reset)
        return connect_row(RowKind::Action, "Reset adapter");
    return connect_row(RowKind::Action, "Remove all pairings");
}

Transition BluetoothPlan::slot_select(SlotId slot, PageCall& at) {
    TASTY_SEAT_BODY(BluetoothPlan);
    if (const std::optional<std::size_t> index = kDevices.subscript_of(slot)) {
        device_revealed_[*index] = true;
        return Transition{};
    }
    switch (slot.named<Slot>()) {
        case Slot::Name:
            name_revealed_ = true;
            return Transition{};
        case Slot::Address:
            address_revealed_ = true;
            return Transition{};
        case Slot::Pair:
            return Transition::push(PageId::BtPair, PageArg{PairStart::Pick});
        case Slot::Paired:
            return Transition::push(PageId::BtDevices);
        case Slot::Status:
        case Slot::Powered:
            return Transition{};
        case Slot::Count:
            break;
    }
    switch (pinned_of(slot)) {
        case Pinned::Reset:
            (void)send(infra::make<Request>(Request::BtResetAdapter{}), at);
            return Transition{};
        case Pinned::RemoveAll:
            return ask(slot, "Remove all pairings?", kRemoveBody, kYesNo, kOnNo, false, at);
        case Pinned::Count:
            break;
    }
    return Transition{};
}

Footnote BluetoothPlan::row_footnote(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(BluetoothPlan);
    return host_.access_.footnote(row_key(i), at);
}

infra::Tally BluetoothPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(BluetoothPlan);
    return ConnectSlotPlan::refusals().sum(host_.refusals_).sum(host_.access_.refusals());
}

ISettingHost::Shown BluetoothPlan::SettingsHost::shown(
    svc::SettingId id,
    const PageView& at
) const {
    TASTY_SEAT_BODY(SettingsHost);
    return access_.shown(id, at);
}

void BluetoothPlan::SettingsHost::step(svc::SettingId id, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(SettingsHost);
    access_.step(id, dir, at);
}

Transition BluetoothPlan::SettingsHost::open(svc::SettingId id, PageCall& at) {
    TASTY_SEAT_BODY(SettingsHost);
    return access_.open(id, at);
}

void BluetoothPlan::SettingsHost::refuse() {
    TASTY_SEAT_BODY(SettingsHost);
    refusals_.add();
}

void BluetoothPlan::SettingsHost::set(
    svc::SettingId id,
    const svc::SettingEdit& edit,
    PageCall& at
) {
    TASTY_SEAT_BODY(SettingsHost);
    (void)access_.write(id, edit, at);
}

Transition BluetoothPlan::slot_confirmed(SlotId slot, RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(BluetoothPlan);
    (void)slot;
    if (choice == kYes)
        (void)send(infra::make<Request>(Request::BtRemoveAll{}), at);
    return Transition::pop();
}

std::optional<Transition> BluetoothPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(BluetoothPlan);
    if (const std::optional<Transition> said = ConnectSlotPlan::answer(answer, at))
        return said;
    return host_.access_.answer(answer, at);
}

}
