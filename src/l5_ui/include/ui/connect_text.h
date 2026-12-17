// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "app/hd/icon_id.h"
#include "app/hd/page_description.h"
#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "os/connect/freq_mhz.h"
#include "os/connect/signal_dbm.h"
#include "os/connect/wifi_security.h"
#include "svc/connect/bt_device_view.h"
#include "svc/connect/bt_failure.h"
#include "svc/connect/bt_view.h"
#include "svc/connect/net_view.h"
#include "svc/connect/wifi_failure.h"
#include "svc/connect/wifi_scan_view.h"
#include "svc/connect/wifi_view.h"
#include "ui/connect_views.h"
#include "ui/privacy_mask.h"
#include "ui/slot_id.h"
#include "ui/slot_range.h"

namespace mister::ui {

using ConnectCell = decltype(app::hd::PageDescription::Row::value);

[[nodiscard]] app::hd::PageDescription::Row connect_row(
    app::hd::PageDescription::RowKind kind,
    std::string_view label,
    std::string_view value = {}
);

[[nodiscard]] ConnectCell wifi_cell(
    const std::optional<svc::connect::WifiView>& view,
    PrivacyMask mask
);
[[nodiscard]] ConnectCell bt_cell(const std::optional<svc::connect::BtView>& view);

[[nodiscard]] ConnectCell scan_cell(const svc::connect::WifiScanViewRow& row);
[[nodiscard]] std::string_view wifi_security_text(os::connect::WifiSecurity security);

[[nodiscard]] ConnectCell signal_cell(os::connect::SignalDbm signal);
[[nodiscard]] app::hd::IconId signal_icon(const std::optional<os::connect::SignalDbm>& signal);

[[nodiscard]] ConnectCell band_channel_cell(os::connect::FreqMhz freq);

[[nodiscard]] app::hd::IconId bt_icon(const ConnectViews& views, bool pairing_page = false);

[[nodiscard]] ConnectCell lan_cell(const std::optional<svc::connect::NetView>& view);

[[nodiscard]] app::hd::IconId net_icon(const ConnectViews& views);

[[nodiscard]] std::string bt_row_name(const svc::connect::BtDeviceViewRow& row, PrivacyMask mask);

[[nodiscard]] inline infra::OptRef<const svc::connect::BtDeviceViewRow> device_at(
    const ConnectViews& views,
    SlotRange devices,
    SlotId slot
) {
    const std::optional<std::size_t> at = devices.subscript_of(slot);
    if (!views.devices || !at || !views.devices->rows[*at])
        return std::nullopt;
    return infra::OptRef<const svc::connect::BtDeviceViewRow>{*views.devices->rows[*at]};
}

[[nodiscard]] std::string_view wifi_failure_text(svc::connect::WifiFailure failure);
[[nodiscard]] std::string_view bt_failure_text(svc::connect::BtFailure failure);

}
