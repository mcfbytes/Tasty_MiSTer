// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <type_traits>

#include "infra/seat.h"
#include "os/connect/host_name.h"
#include "os/connect/ipv4_addr.h"
#include "os/connect/net_if_facts.h"
#include "svc/connect/view_gen.h"

namespace mister::svc::connect {

struct NetSummary {
    TASTY_SEAT_EXEMPT(component);
    bool wired_has_address = false;
    bool wifi_has_address = false;

    bool wired_adapter = false;

    std::optional<os::connect::Ipv4Addr> lan_address{};
    os::connect::NetIfKind lan_kind = os::connect::NetIfKind::Other;

    std::optional<os::connect::Ipv4Addr> eth0_address{};
    std::optional<os::connect::Ipv4Addr> wlan_address{};

    [[nodiscard]] static NetSummary of(std::span<const os::connect::NetIfFacts> ifs) noexcept;
    friend bool operator==(const NetSummary&, const NetSummary&) = default;
};

struct NetView {
    TASTY_SEAT_EXEMPT(component);
    static constexpr std::size_t kInterfaces = 4;
    static constexpr std::size_t kResolvers = 3;

    ViewGen gen{};
    NetSummary summary{};

    bool detail = false;
    std::optional<os::connect::HostName> host_name{};
    std::array<std::optional<os::connect::NetIfFacts>, kInterfaces> interfaces{};
    std::array<std::optional<os::connect::Ipv4Addr>, kResolvers> resolvers{};

    [[nodiscard]] bool same_facts(const NetView& o) const noexcept {
        return summary == o.summary
            && detail == o.detail
            && host_name == o.host_name
            && interfaces == o.interfaces
            && resolvers == o.resolvers;
    }
};

static_assert(std::is_trivially_copyable_v<NetView>);

}
