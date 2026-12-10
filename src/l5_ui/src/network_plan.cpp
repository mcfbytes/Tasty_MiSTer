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

NetworkPlan::NetworkPlan(const HdPlanInputs& in)
    : ConnectSlotPlan(in, named_rows<Slot>()),
      access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm) {
    TASTY_SEAT_BODY(NetworkPlan);
    const RowSpan<const std::reference_wrapper<IRow>> slots{ConnectSlotPlan::rows()};
    const RowCount head = slots.size() - pinned();
    for (const RowIndex i : ui::rows(head))
        refs_.push_back(slots[i]);
    refs_.emplace_back(privacy_);
    for (const RowIndex i : ui::rows(row_after(head), pinned()))
        refs_.push_back(slots[i]);
}

PageId NetworkPlan::id() const {
    TASTY_SEAT_BODY(NetworkPlan);
    return PageId::Network;
}

std::string_view NetworkPlan::title() const {
    TASTY_SEAT_BODY(NetworkPlan);
    return "Network";
}

std::span<const std::reference_wrapper<IRow>> NetworkPlan::rows() const {
    TASTY_SEAT_BODY(NetworkPlan);
    return refs_;
}

RowCx NetworkPlan::row_cx() const {
    TASTY_SEAT_BODY(NetworkPlan);
    return RowCx{.settings = infra::OptRef<ISettingHost>{host_}};
}

RowCount NetworkPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(NetworkPlan);
    return kOneRow;
}

Footnote NetworkPlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(NetworkPlan);
    Footnote note = access_.footnote(focused);
    if (focused.key() == setting_row_key(svc::SettingId::HdStreamPrivacy))
        (void)note.help.assign(kPrivacyHelp);
    return note;
}

infra::Tally NetworkPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(NetworkPlan);
    return refusals_.sum(access_.refusals()).sum(ConnectSlotPlan::refusals());
}

ConnectDemand NetworkPlan::connect_demand() const {
    TASTY_SEAT_BODY(NetworkPlan);
    return ConnectDemand::wifi_page();
}

bool NetworkPlan::slot_shown(SlotId slot) const {
    TASTY_SEAT_BODY(NetworkPlan);
    if (!slot.is(Slot::Saved))
        return true;
    return views().saved && views().saved->rows[0].has_value();
}

app::hd::PageDescription::Row NetworkPlan::slot_describe(SlotId slot) const {
    TASTY_SEAT_BODY(NetworkPlan);
    switch (slot.named<Slot>()) {
        case Slot::Connection: {
            app::hd::PageDescription::Row row = connect_row(
                RowKind::Value,
                "Connection",
                lan_cell(views().net).view()
            );
            row.value_icon = net_icon(views());
            return row;
        }
        case Slot::Wifi:
            return connect_row(
                RowKind::Value,
                "Wi-Fi",
                wifi_cell(views().wifi, privacy_mask_of(ctx_)).view()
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

Transition NetworkPlan::slot_select(SlotId slot) {
    TASTY_SEAT_BODY(NetworkPlan);
    switch (slot.named<Slot>()) {
        case Slot::Connection:
        case Slot::NetStatus:
            return Transition::push(PageId::HdStatusPane, PageArg{StatusPane::NetworkStatus});
        case Slot::Wifi:
            if (!views().wifi || views().wifi->presence == svc::connect::WifiPresence::NoAdapter) {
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

ISettingHost::Shown NetworkPlan::shown(svc::SettingId id) const {
    TASTY_SEAT_BODY(NetworkPlan);
    return access_.shown(id);
}

void NetworkPlan::step(svc::SettingId id, CycleDir dir) {
    TASTY_SEAT_BODY(NetworkPlan);
    access_.step(id, dir);
}

Transition NetworkPlan::open(svc::SettingId id) {
    TASTY_SEAT_BODY(NetworkPlan);
    return access_.open(id);
}

void NetworkPlan::refuse() {
    TASTY_SEAT_BODY(NetworkPlan);
    refusals_.add();
}

void NetworkPlan::set(svc::SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(NetworkPlan);
    (void)access_.write(id, edit);
}

}
