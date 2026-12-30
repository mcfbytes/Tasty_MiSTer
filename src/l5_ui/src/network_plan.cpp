// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/message_sum.h"
#include "ui/network_plan.h"

#include "infra/opt_ref.h"
#include "ui/connect_text.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "ui/status_pane.h"

namespace mister::ui {
namespace {

using RowKind = app::hd::PageDescription::RowKind;

enum class Slot : std::uint8_t { Connection, Wifi, Saved, NetStatus, Services, Advanced, Count };

constexpr std::string_view
    kPrivacyHelp = "Masks Wi-Fi and Bluetooth names, hardware addresses, public IPs. LAN IP stays.";

}

NetworkPlan::NetworkPlan(const HdPlanInputs&)
    : ConnectSlotPlan(named_rows<Slot>()),
      privacy_(std::make_unique<SettingRow>(svc::SettingId::HdStreamPrivacy)) {
    TASTY_SEAT_BODY(NetworkPlan);
    insert_settings(SlotId::of(Slot::Advanced), kOneRow);
}

PageId NetworkPlan::id() const {
    TASTY_SEAT_BODY(NetworkPlan);
    return PageId::Network;
}

std::string_view NetworkPlan::title() const {
    TASTY_SEAT_BODY(NetworkPlan);
    return "Network";
}

infra::OptRef<IRow> NetworkPlan::setting_row_(RowIndex) const {
    TASTY_SEAT_BODY(NetworkPlan);
    return infra::OptRef<IRow>{*privacy_};
}

RowView NetworkPlan::setting_view_(const PageView& at) const {
    TASTY_SEAT_BODY(NetworkPlan);
    return RowView{.at = at, .settings = infra::OptRef<const ISettingHost>{host_}};
}

RowCx NetworkPlan::setting_cx_(PageCall& at) {
    TASTY_SEAT_BODY(NetworkPlan);
    return RowCx{.at = at, .settings = infra::OptRef<ISettingHost>{host_}};
}

RowCount NetworkPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(NetworkPlan);
    return kOneRow;
}

Footnote NetworkPlan::row_footnote(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(NetworkPlan);
    const std::optional<RowKey> key = row_key(i);
    Footnote note = host_.access_.footnote(key, at);
    if (key == setting_row_key(svc::SettingId::HdStreamPrivacy))
        (void)note.help.assign(kPrivacyHelp);
    return note;
}

infra::Tally NetworkPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(NetworkPlan);
    return host_.refusals_.sum(host_.access_.refusals()).sum(ConnectSlotPlan::refusals());
}

ConnectDemand NetworkPlan::connect_demand() const {
    TASTY_SEAT_BODY(NetworkPlan);
    return ConnectDemand::wifi_page();
}

bool NetworkPlan::slot_shown(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(NetworkPlan);
    if (!slot.is(Slot::Saved))
        return true;
    return views(at).saved && views(at).saved->rows[0].has_value();
}

app::hd::PageDescription::Row NetworkPlan::slot_describe(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(NetworkPlan);
    switch (slot.named<Slot>()) {
        case Slot::Connection: {
            app::hd::PageDescription::Row row = connect_row(
                RowKind::Value,
                "Connection",
                lan_cell(views(at).net).view()
            );
            row.value_icon = net_icon(views(at));
            return row;
        }
        case Slot::Wifi:
            return connect_row(
                RowKind::Value,
                "Wi-Fi",
                wifi_cell(views(at).wifi, privacy_mask_of(at.ctx)).view()
            );
        case Slot::Saved:
            return connect_row(RowKind::Submenu, "Saved networks");
        case Slot::NetStatus:
            return connect_row(RowKind::Submenu, "Network status");
        case Slot::Services: {
            app::hd::PageDescription::Row row = connect_row(RowKind::Submenu, "Services");
            row.icon = app::hd::IconId::Services;
            return row;
        }
        case Slot::Advanced:
        case Slot::Count:
            break;
    }
    return connect_row(RowKind::Submenu, "Advanced");
}

Transition NetworkPlan::slot_select(SlotId slot, PageCall& at) {
    TASTY_SEAT_BODY(NetworkPlan);
    switch (slot.named<Slot>()) {
        case Slot::Connection:
        case Slot::NetStatus:
            return Transition::push(PageId::HdStatusPane, PageArg{StatusPane::NetworkStatus});
        case Slot::Wifi:
            if (!views(at.view()).wifi
                || views(at.view()).wifi->presence == svc::connect::WifiPresence::NoAdapter) {
                return Transition{};
            }
            return Transition::push(PageId::WifiNetworks);
        case Slot::Saved:
            return Transition::push(PageId::WifiSaved);
        case Slot::Services:
            return Transition::push(PageId::HdServices);
        case Slot::Advanced:
        case Slot::Count:
            break;
    }
    return Transition::push(PageId::WifiAdvanced);
}

ISettingHost::Shown NetworkPlan::SettingsHost::shown(svc::SettingId id, const PageView& at) const {
    TASTY_SEAT_BODY(SettingsHost);
    return access_.shown(id, at);
}

void NetworkPlan::SettingsHost::step(svc::SettingId id, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(SettingsHost);
    access_.step(id, dir, at);
}

Transition NetworkPlan::SettingsHost::open(svc::SettingId id, PageCall& at) {
    TASTY_SEAT_BODY(SettingsHost);
    return access_.open(id, at);
}

void NetworkPlan::SettingsHost::refuse() {
    TASTY_SEAT_BODY(SettingsHost);
    refusals_.add();
}

void NetworkPlan::SettingsHost::set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) {
    TASTY_SEAT_BODY(SettingsHost);
    (void)access_.write(id, edit, at);
}

std::optional<Transition> NetworkPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(NetworkPlan);
    if (const std::optional<Transition> said = ConnectSlotPlan::answer(answer, at))
        return said;
    return host_.access_.answer(answer, at);
}

}
