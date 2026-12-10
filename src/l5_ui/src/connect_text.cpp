// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/connect_text.h"

#include <array>
#include <cstdint>

#include "infra/decimal_text.h"
#include "os/connect/net_if_facts.h"
#include "os/connect/wifi_security.h"
#include "svc/connect/bt_activity.h"
#include "svc/connect/bt_presence.h"
#include "svc/connect/wifi_link.h"
#include "svc/connect/wifi_presence.h"

namespace mister::ui {

using RowKind = app::hd::PageDescription::RowKind;
using app::hd::IconId;

namespace {

constexpr std::string_view kChecking = "Checking...";
constexpr std::string_view kGap = " ";

constexpr std::array<IconId, os::connect::SignalBars::kMax + 1> kBarIcons{
    IconId::WifiBars0,
    IconId::WifiBars1,
    IconId::WifiBars2,
    IconId::WifiBars3,
    IconId::WifiBars4
};

using os::connect::FreqMhz;

struct WifiChannel {
    int v = 0;

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }
};

struct WifiBand {
    std::string_view name;
    FreqMhz floor;
    FreqMhz ceiling;
    FreqMhz channel0;

    [[nodiscard]] constexpr bool holds(FreqMhz f) const noexcept {
        return f.mhz() >= floor.mhz() && f.mhz() < ceiling.mhz();
    }

    [[nodiscard]] constexpr WifiChannel channel_of(FreqMhz f) const noexcept {
        constexpr int kStepMhz = 5;
        return WifiChannel{(f.mhz() - channel0.mhz()) / kStepMhz};
    }
};

constexpr std::array kWifiBands{
    WifiBand{
        .name = "2.4 GHz",
        .floor = FreqMhz::of(2407),
        .ceiling = FreqMhz::of(2500),
        .channel0 = FreqMhz::of(2407)
    },
    WifiBand{
        .name = "5 GHz",
        .floor = FreqMhz::of(4900),
        .ceiling = FreqMhz::of(5900),
        .channel0 = FreqMhz::of(5000)
    },
    WifiBand{
        .name = "6 GHz",
        .floor = FreqMhz::of(5925),
        .ceiling = FreqMhz::of(7125),
        .channel0 = FreqMhz::of(5950)
    },
};

struct OffLadderChannel {
    FreqMhz centre;
    WifiChannel channel;
};

constexpr OffLadderChannel kChannel14{.centre = FreqMhz::of(2484), .channel = WifiChannel{14}};

std::string_view lan_kind_text(os::connect::NetIfKind kind) {
    switch (kind) {
        case os::connect::NetIfKind::Wired:
            return "Wired";
        case os::connect::NetIfKind::Wireless:
            return "Wi-Fi";
        case os::connect::NetIfKind::Other:
            break;
    }
    return "Network";
}

ConnectCell channel_cell(std::string_view band, WifiChannel channel) {
    ConnectCell out{};
    (void)out.assign(band);
    (void)out.append(", channel ");
    (void)out.append(channel.text().view());
    return out;
}

ConnectCell cell_of(std::string_view text) {
    ConnectCell out{};
    (void)out.assign(text);
    return out;
}

bool wired_adapter(const ConnectViews& views) noexcept {
    if (!views.net)
        return false;
    if (views.net->summary.wired_adapter)
        return true;
    if (!views.net->detail)
        return false;
    for (const std::optional<os::connect::NetIfFacts>& i : views.net->interfaces) {
        if (i && i->kind == os::connect::NetIfKind::Wired)
            return true;
    }
    return false;
}

}

std::string_view wifi_security_text(os::connect::WifiSecurity security) {
    switch (security) {
        case os::connect::WifiSecurity::Open:
            return "open";
        case os::connect::WifiSecurity::Psk:
            return "WPA2";
        case os::connect::WifiSecurity::PskSae:
            return "WPA2/3";
        case os::connect::WifiSecurity::Sae:
            return "WPA3";
        case os::connect::WifiSecurity::Unsupported:
            return "n/a";
    }
    return {};
}

ConnectCell signal_cell(os::connect::SignalDbm signal) {
    ConnectCell out{};
    (void)out.assign(signal.text().view());
    (void)out.append(" dBm");
    return out;
}

IconId signal_icon(const std::optional<os::connect::SignalDbm>& signal) {
    if (!signal)
        return IconId::WifiBars0;
    return kBarIcons[signal->bars().filled()];
}

ConnectCell band_channel_cell(os::connect::FreqMhz freq) {
    for (const WifiBand& band : kWifiBands) {
        if (!band.holds(freq))
            continue;
        if (freq == kChannel14.centre)
            return channel_cell(band.name, kChannel14.channel);
        return channel_cell(band.name, band.channel_of(freq));
    }
    ConnectCell out{};
    (void)out.assign(freq.text().view());
    (void)out.append(" MHz");
    return out;
}

IconId bt_icon(const ConnectViews& views, bool pairing_page) {
    using svc::connect::BtPresence;
    if (!views.bt)
        return IconId::None;
    const svc::connect::BtView& bt = *views.bt;
    if (bt.presence != BtPresence::Off && bt.presence != BtPresence::Ready)
        return IconId::None;
    if (pairing_page || bt.activity.kind() == svc::connect::BtActivity::Kind::Pairing)
        return IconId::BtPairing;
    if (bt.presence == BtPresence::Off || !bt.powered)
        return IconId::BtOff;
    if (views.devices) {
        for (const std::optional<svc::connect::BtDeviceViewRow>& row : views.devices->rows) {
            if (!row)
                break;
            if (row->connected)
                return IconId::BtConnected;
        }
    }
    return IconId::Bluetooth;
}

ConnectCell lan_cell(const std::optional<svc::connect::NetView>& view) {
    if (!view)
        return cell_of(kChecking);
    const svc::connect::NetSummary& summary = view->summary;
    if (!summary.lan_address)
        return cell_of("No network");
    ConnectCell out{};
    (void)out.assign(lan_kind_text(summary.lan_kind));
    (void)out.append(kGap);
    (void)out.append(summary.lan_address->text().view());
    return out;
}

IconId net_icon(const ConnectViews& views) {
    if (views.net && views.net->summary.wired_has_address)
        return IconId::NetWired;
    if (views.net && views.net->summary.wifi_has_address)
        return signal_icon(views.wifi ? views.wifi->signal : std::nullopt);
    const bool wifi_adapter = views.wifi
        && views.wifi->presence != svc::connect::WifiPresence::NoAdapter;
    return wifi_adapter || wired_adapter(views) ? IconId::NetNone : IconId::None;
}

app::hd::PageDescription::Row connect_row(
    RowKind kind,
    std::string_view label,
    std::string_view value
) {
    app::hd::PageDescription::Row row{};
    row.kind = kind;
    (void)row.label.assign(label);
    (void)row.value.assign(value);
    return row;
}

std::string_view wifi_failure_text(svc::connect::WifiFailure failure) {
    switch (failure) {
        case svc::connect::WifiFailure::None:
            return {};
        case svc::connect::WifiFailure::SupplicantWontStart:
            return "Wi-Fi won't start";
        case svc::connect::WifiFailure::ConfUnreadable:
            return "Config unreadable";
        case svc::connect::WifiFailure::WrongKey:
            return "Wrong password";
        case svc::connect::WifiFailure::NotFound:
            return "Network not found";
        case svc::connect::WifiFailure::Rejected:
            return "Rejected";
    }
    return {};
}

std::string_view bt_failure_text(svc::connect::BtFailure failure) {
    switch (failure) {
        case svc::connect::BtFailure::None:
            return {};
        case svc::connect::BtFailure::AuthenticationFailed:
            return "Pairing failed";
        case svc::connect::BtFailure::AuthenticationRejected:
            return "Pairing rejected";
        case svc::connect::BtFailure::AuthenticationCanceled:
            return "Pairing canceled";
        case svc::connect::BtFailure::ConnectionAttemptFailed:
            return "Connect failed";
        case svc::connect::BtFailure::PairTimedOut:
            return "Pairing timed out";
        case svc::connect::BtFailure::Failed:
            return "Failed";
    }
    return {};
}

ConnectCell wifi_cell(const std::optional<svc::connect::WifiView>& view, PrivacyMask mask) {
    if (!view)
        return cell_of(kChecking);
    switch (view->presence) {
        case svc::connect::WifiPresence::NoAdapter:
            return cell_of("No adapter");
        case svc::connect::WifiPresence::NoSupplicant:
            return cell_of("Starting Wi-Fi...");
        case svc::connect::WifiPresence::Ready:
            break;
    }
    if (view->failure != svc::connect::WifiFailure::None)
        return cell_of(wifi_failure_text(view->failure));
    switch (view->link) {
        case svc::connect::WifiLink::Connected: {
            ConnectCell out{};
            if (view->ssid)
                (void)out.assign(
                    mask.shown(PrivateKind::WifiName, view->ssid->display().view(), false)
                );
            if (view->signal) {
                (void)out.append(kGap);
                (void)out.append(view->signal->bars().text().view());
            }
            return out.empty() ? cell_of("Connected") : out;
        }
        case svc::connect::WifiLink::Associating:
        case svc::connect::WifiLink::Handshake:
            return cell_of("Connecting...");
        case svc::connect::WifiLink::Scanning:
            return cell_of("Scanning...");
        case svc::connect::WifiLink::Disabled:
            return cell_of("Off");
        case svc::connect::WifiLink::Disconnected:
            return cell_of("Not connected");
    }
    return {};
}

ConnectCell bt_cell(const std::optional<svc::connect::BtView>& view) {
    if (!view)
        return cell_of(kChecking);
    switch (view->presence) {
        case svc::connect::BtPresence::NoBus:
            return cell_of("Bluetooth is off");
        case svc::connect::BtPresence::NoDaemon:
            return cell_of("Not running");
        case svc::connect::BtPresence::NoAdapter:
            return cell_of("No adapter");
        case svc::connect::BtPresence::Off:
            return cell_of("Off");
        case svc::connect::BtPresence::Ready:
            break;
    }
    switch (view->activity.kind()) {
        case svc::connect::BtActivity::Kind::Discovering:
            return cell_of("Searching...");
        case svc::connect::BtActivity::Kind::Pairing:
            return cell_of("Pairing...");
        case svc::connect::BtActivity::Kind::Connecting:
            return cell_of("Connecting...");
        case svc::connect::BtActivity::Kind::Idle:
            break;
    }
    if (view->failure != svc::connect::BtFailure::None)
        return cell_of(bt_failure_text(view->failure));
    return cell_of("Ready");
}

ConnectCell scan_cell(const svc::connect::WifiScanViewRow& row) {
    ConnectCell out{};
    (void)out.assign(row.signal.bars().text().view());
    (void)out.append(kGap);
    (void)out.append(row.saved ? std::string_view{"saved"} : wifi_security_text(row.security));
    return out;
}

std::string bt_row_name(const svc::connect::BtDeviceViewRow& row, PrivacyMask mask) {
    if (row.name.empty())
        return mask.shown(PrivateKind::BtAddress, row.addr.format().view(), false);
    return mask.shown(PrivateKind::BtName, row.name.view(), false);
}

}
