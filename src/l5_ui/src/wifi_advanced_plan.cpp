// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/wifi_advanced_plan.h"

#include <array>
#include <optional>
#include <string>

#include "infra/message_sum.h"
#include "os/connect/wpa_state.h"
#include "svc/connect/connect_request.h"
#include "ui/connect_text.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "ui/privacy_mask.h"

namespace mister::ui {
namespace {

using RowKind = app::hd::PageDescription::RowKind;
using Request = svc::connect::ConnectRequest;

enum class Slot : std::uint8_t {
    Name,
    Signal,
    Band,
    Security,
    Bssid,
    Interface,
    State,
    LastFailure,
    Country,
    Hidden,
    ForgetAll,
    Count,
};

constexpr std::array<std::string_view, 2> kYesNo{"Yes", "No"};
constexpr std::array<std::string_view, 1> kForgetBody{"Every saved network is removed."};
constexpr RowIndex kOnNo = RowIndex::truncating(1);
constexpr RowIndex kYes = RowIndex::truncating(0);
constexpr std::string_view kNone = "-";

std::optional<os::connect::WifiSecurity> joined_security(const ConnectViews& views) {
    if (!views.wifi || !views.wifi->ssid || !views.scan)
        return std::nullopt;
    for (const auto& row : views.scan->rows) {
        if (!row)
            break;
        if (row->ssid == *views.wifi->ssid)
            return row->security;
    }
    return std::nullopt;
}

}

WifiAdvancedPlan::WifiAdvancedPlan(const HdPlanInputs&) : ConnectSlotPlan(named_rows<Slot>()) {
    TASTY_SEAT_BODY(WifiAdvancedPlan);
}

PageId WifiAdvancedPlan::id() const {
    TASTY_SEAT_BODY(WifiAdvancedPlan);
    return PageId::WifiAdvanced;
}

std::string_view WifiAdvancedPlan::title() const {
    TASTY_SEAT_BODY(WifiAdvancedPlan);
    return "Connection details";
}

ConnectDemand WifiAdvancedPlan::connect_demand() const {
    TASTY_SEAT_BODY(WifiAdvancedPlan);
    return ConnectDemand::wifi_page();
}

bool WifiAdvancedPlan::slot_shown(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(WifiAdvancedPlan);
    if (slot.is(Slot::LastFailure)) {
        return views(at).wifi && views(at).wifi->failure != svc::connect::WifiFailure::None;
    }
    return true;
}

app::hd::PageDescription::Row WifiAdvancedPlan::slot_describe(
    SlotId slot,
    const PageView& at
) const {
    TASTY_SEAT_BODY(WifiAdvancedPlan);
    const std::optional<svc::connect::WifiView>& v = views(at).wifi;
    switch (slot.named<Slot>()) {
        case Slot::Name: {
            if (!v || !v->ssid || v->ssid->empty())
                return connect_row(RowKind::Value, "Network name", kNone);
            const std::string text = privacy_mask_of(at.ctx).shown(
                PrivateKind::WifiName,
                v->ssid->display().view(),
                name_revealed_
            );
            return connect_row(RowKind::Value, "Network name", text);
        }
        case Slot::Signal: {
            if (!v || !v->signal)
                return connect_row(RowKind::Value, "Signal", kNone);
            app::hd::PageDescription::Row row = connect_row(
                RowKind::Value,
                "Signal",
                signal_cell(*v->signal).view()
            );
            row.value_icon = signal_icon(v->signal);
            return row;
        }
        case Slot::Band:
            return connect_row(
                RowKind::Value,
                "Band and channel",
                v && v->freq ? band_channel_cell(*v->freq).view() : kNone
            );
        case Slot::Security: {
            const std::optional<os::connect::WifiSecurity> security = joined_security(views(at));
            return connect_row(
                RowKind::Value,
                "Security",
                security ? wifi_security_text(*security) : kNone
            );
        }
        case Slot::Bssid: {
            if (!v || !v->bssid)
                return connect_row(RowKind::Value, "BSSID", kNone);
            const std::string text = privacy_mask_of(at.ctx).shown(
                PrivateKind::Bssid,
                v->bssid->format().view(),
                bssid_revealed_
            );
            return connect_row(RowKind::Value, "BSSID", text);
        }
        case Slot::Interface:
            return connect_row(
                RowKind::Value,
                "Interface",
                v && v->ifname ? v->ifname->view() : kNone
            );
        case Slot::State:
            return connect_row(
                RowKind::Value,
                "Link state",
                v ? os::connect::wpa_state_text(v->wpa_state) : kNone
            );
        case Slot::LastFailure:
            return connect_row(
                RowKind::Value,
                "Last failure",
                v ? wifi_failure_text(v->failure) : kNone
            );
        case Slot::Country:
            return connect_row(
                RowKind::Submenu,
                "Country",
                v && v->country ? v->country->code() : kNone
            );
        case Slot::Hidden:
            return connect_row(RowKind::Action, "Join hidden network");
        case Slot::ForgetAll:
        case Slot::Count:
            break;
    }
    return connect_row(RowKind::Action, "Forget all networks");
}

Transition WifiAdvancedPlan::slot_select(SlotId slot, PageCall& at) {
    TASTY_SEAT_BODY(WifiAdvancedPlan);
    switch (slot.named<Slot>()) {
        case Slot::Country:
            return Transition::push(PageId::CountryPick);
        case Slot::Hidden:
            return request_text(slot, TextEntryKind::HiddenSsid, "Network name", false, at);
        case Slot::ForgetAll:
            return ask(slot, "Forget all networks?", kForgetBody, kYesNo, kOnNo, false, at);
        case Slot::Name:
            name_revealed_ = true;
            break;
        case Slot::Bssid:
            bssid_revealed_ = true;
            break;
        case Slot::Signal:
        case Slot::Band:
        case Slot::Security:
        case Slot::Interface:
        case Slot::State:
        case Slot::LastFailure:
        case Slot::Count:
            break;
    }
    return Transition{};
}

Transition WifiAdvancedPlan::slot_confirmed(SlotId slot, RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(WifiAdvancedPlan);
    (void)slot;
    if (choice == kYes)
        (void)send(infra::make<Request>(Request::WifiForgetAll{}), at);
    return Transition::pop();
}

Transition WifiAdvancedPlan::slot_entered(
    SlotId slot,
    const TextEntryResult& result,
    PageCall& at
) {
    TASTY_SEAT_BODY(WifiAdvancedPlan);
    (void)slot;
    if (const auto name = infra::as<TextEntryResult::Ssid>(result)) {
        hidden_ = name->value;
        scratch_.assign(name->value.display().view());
        return request_text(
            SlotId::of(Slot::Hidden),
            TextEntryKind::Passphrase,
            scratch_,
            true,
            at
        );
    }
    auto pass = infra::as<TextEntryResult::Passphrase>(result);
    if (!pass)
        return Transition::pop();
    Request::WifiJoin join{};
    join.security = os::connect::WifiSecurity::Psk;
    join.hidden = true;
    join.ssid = hidden_;
    join.pass = pass->value;
    Request request = infra::make<Request>(join);
    const bool sent = send(request, at);
    explicit_bzero(&request, sizeof(request));
    join.pass.scrub();
    pass->value.scrub();

    return sent ? Transition::pop() : Transition{};
}

}
