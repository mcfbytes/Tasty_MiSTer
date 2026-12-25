// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/connect/net_view.h"

#include <optional>
#include <span>
#include <string_view>

namespace mister::svc::connect {
namespace {

[[nodiscard]] bool has_address(const os::connect::NetIfFacts& facts) noexcept {
    return facts.link_up && facts.ipv4.has_value() && !facts.ipv4->is_link_local();
}

constexpr std::string_view kStockWired = "eth0";
constexpr std::string_view kStockWifi = "wlan";

void fold_stock_addresses(std::span<const os::connect::NetIfFacts> ifs, NetSummary& out) noexcept {
    std::string_view wifi_name{};
    for (const os::connect::NetIfFacts& facts : ifs) {
        if (!facts.last_ipv4)
            continue;
        const std::string_view name = facts.name.view();
        if (name == kStockWired)
            out.eth0_address = facts.last_ipv4;
        if (!name.starts_with(kStockWifi) || name < wifi_name)
            continue;
        wifi_name = name;
        out.wlan_address = facts.last_ipv4;
    }
}

}

NetSummary NetSummary::of(std::span<const os::connect::NetIfFacts> ifs) noexcept {
    NetSummary out{};
    fold_stock_addresses(ifs, out);
    std::optional<os::connect::Ipv4Addr> wifi_address{};
    for (const auto& facts : ifs) {
        if (facts.kind == os::connect::NetIfKind::Wired)
            out.wired_adapter = true;
        if (!has_address(facts))
            continue;
        if (facts.kind == os::connect::NetIfKind::Wired) {
            if (!out.wired_has_address)
                out.lan_address = facts.ipv4;
            out.wired_has_address = true;
        } else if (facts.kind == os::connect::NetIfKind::Wireless) {
            if (!out.wifi_has_address)
                wifi_address = facts.ipv4;
            out.wifi_has_address = true;
        }
    }
    if (out.wired_has_address) {
        out.lan_kind = os::connect::NetIfKind::Wired;
    } else if (out.wifi_has_address) {
        out.lan_address = wifi_address;
        out.lan_kind = os::connect::NetIfKind::Wireless;
    }
    return out;
}

}
