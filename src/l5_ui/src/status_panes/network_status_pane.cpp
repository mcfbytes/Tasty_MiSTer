// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_panes/network_status_pane.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/hd/page_description.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "os/connect/net_if_facts.h"
#include "ui/connect_demand.h"
#include "ui/connect_port.h"
#include "ui/page_context.h"
#include "ui/privacy_mask.h"
#include "ui/status_pane.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_parts.h"

#include "status_words.h"

namespace mister::ui {

namespace {

using RowKind = app::hd::PageDescription::RowKind;
using svc::connect::NetView;

constexpr std::string_view kMbps = " Mb/s";

std::string_view net_kind_word(os::connect::NetIfKind kind) {
    switch (kind) {
        case os::connect::NetIfKind::Wired:
            return "Wired";
        case os::connect::NetIfKind::Wireless:
            return "Wi-Fi";
        case os::connect::NetIfKind::Other:
            break;
    }
    return "Other";
}

std::string_view source_word(os::connect::AddrSource source) {
    switch (source) {
        case os::connect::AddrSource::Dhcp:
            return "DHCP";
        case os::connect::AddrSource::Static:
            return "Static";
        case os::connect::AddrSource::Unknown:
            break;
    }
    return kUnknown;
}

bool is_global(const os::connect::Ipv6Addr& addr) {
    return !addr.is_link_local() && !addr.is_private();
}

}

NetworkStatusPane::NetworkStatusPane(const HdPlanInputs& in)
    : StatusPaneOf(
          in,
          Brief{.title = "Network status", .connect = ConnectDemand::net_page()},
          layout_()
      ) {
    TASTY_SEAT_BODY(NetworkStatusPane);
}

auto NetworkStatusPane::layout_() -> Layout {
    Layout out;
    out.add(NetItem::Name);
    out.add(NetItem::None);
    for (std::size_t i = 0; i < NetView::kInterfaces; ++i) {
        for (const NetItem item :
             {NetItem::Header,
              NetItem::Link,
              NetItem::Address,
              NetItem::Ipv6,
              NetItem::Ipv6More,
              NetItem::Mac,
              NetItem::Gateway,
              NetItem::From,
              NetItem::Lease})
            out.add(item, PaneUnit{i});
    }
    for (std::size_t i = 0; i < NetView::kResolvers; ++i)
        out.add(NetItem::Dns, PaneUnit{i});
    return out;
}

infra::OptRef<const NetView> NetworkStatusPane::net_(const StatusPaneParts& parts) const {
    if (!parts.ctx().connect)
        return {};
    const std::optional<NetView>& held = parts.ctx().connect->views().net;
    if (!held)
        return {};
    return infra::OptRef<const NetView>{*held};
}

bool NetworkStatusPane::do_shown(const StatusPaneParts& parts, NetItem item, PaneUnit unit) const {
    const infra::OptRef<const NetView> net = net_(parts);
    switch (item) {
        case NetItem::Name:
            return true;
        case NetItem::None: {
            if (!net || !net->detail)
                return false;
            for (const auto& face : net->interfaces)
                if (face)
                    return false;
            return true;
        }
        case NetItem::Header:
        case NetItem::Link:
        case NetItem::Address:
        case NetItem::Ipv6:
        case NetItem::Ipv6More:
        case NetItem::Mac:
        case NetItem::Gateway:
        case NetItem::From:
        case NetItem::Lease: {
            if (!net || !net->detail || !infra::at_index(net->interfaces, unit))
                return false;
            const os::connect::NetIfFacts& face = *infra::at_index(net->interfaces, unit);
            if (item == NetItem::Ipv6More)
                return face.ipv6.back().has_value();
            if (item == NetItem::Lease)
                return face.source == os::connect::AddrSource::Dhcp && face.lease_left.has_value();
            return true;
        }
        case NetItem::Dns:
            return net && net->detail && infra::at_index(net->resolvers, unit).has_value();
    }
    return true;
}

auto NetworkStatusPane::do_line(const StatusPaneParts& parts, NetItem item, PaneUnit unit) const
    -> Line {
    const infra::OptRef<const NetView> net = net_(parts);
    const bool ready = net && net->detail;
    if (item == NetItem::Name) {
        std::string value = parts.unanswered(parts.ctx().connect.has_value());
        if (ready)
            value = net->host_name ? std::string{net->host_name->view()} : std::string{kUnknown};
        return Line{.label = "Name on the network", .value = std::move(value)};
    }
    if (item == NetItem::None)
        return Line{.label = "Interfaces", .value = "None found"};
    if (item == NetItem::Dns) {
        std::string label = "DNS";
        if (unit != PaneUnit{})
            label += " " + std::string{unit.number().view()};
        const bool held = ready && infra::at_index(net->resolvers, unit).has_value();
        return Line{
            .label = std::move(label),
            .value = held ? std::string{infra::at_index(net->resolvers, unit)->text().view()}
                          : std::string{kNone}
        };
    }
    if (!ready || !infra::at_index(net->interfaces, unit))
        return Line{};
    const os::connect::NetIfFacts& face = *infra::at_index(net->interfaces, unit);
    switch (item) {
        case NetItem::Header: {
            std::string label{face.name.view()};
            label += " (";
            label += net_kind_word(face.kind);
            label += ')';
            return Line{.kind = RowKind::Header, .label = std::move(label)};
        }
        case NetItem::Link: {
            std::string value = face.link_up ? "Up" : "Down";
            if (face.link_up && face.speed) {
                value += ", ";
                value += face.speed->text().view();
                value += kMbps;
            }
            return Line{.label = "Link", .value = std::move(value)};
        }
        case NetItem::Address: {
            Line line{.label = "Address", .value = std::string{kNone}};
            if (face.ipv4) {
                line.value = std::string{face.ipv4->text().view()};
                if (face.ipv4_prefix)
                    line.value += "/" + std::string{face.ipv4_prefix->text().view()};
                if (!face.ipv4->is_private())
                    line.private_kind = PrivateKind::GlobalAddress;
            }
            return line;
        }
        case NetItem::Ipv6:
        case NetItem::Ipv6More: {
            const bool more = item == NetItem::Ipv6More;
            const auto& addr = more ? face.ipv6.back() : face.ipv6.front();
            Line line{.label = more ? "IPv6 (2)" : "IPv6", .value = std::string{kNone}};
            if (addr) {
                line.value = std::string{addr->text().view()};
                if (is_global(*addr))
                    line.private_kind = PrivateKind::GlobalAddress;
            }
            return line;
        }
        case NetItem::Mac: {
            Line line{.label = "MAC", .value = std::string{kUnknown}};
            if (face.mac) {
                line.value = std::string{face.mac->text().view()};
                line.private_kind = PrivateKind::MacAddress;
            }
            return line;
        }
        case NetItem::Gateway:
            return Line{
                .label = "Gateway",
                .value = face.gateway ? std::string{face.gateway->text().view()}
                                      : std::string{kNone}
            };
        case NetItem::From:
            return Line{.label = "Address from", .value = std::string{source_word(face.source)}};
        case NetItem::Lease:
            return Line{
                .label = "Lease left",
                .value = face.lease_left ? status_span_text(*face.lease_left)
                                         : std::string{kUnknown}
            };
        case NetItem::Name:
        case NetItem::None:
        case NetItem::Dns:
            break;
    }
    return Line{};
}

}
