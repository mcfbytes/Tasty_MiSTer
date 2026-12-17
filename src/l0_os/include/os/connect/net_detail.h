// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/connect/host_name.h"
#include "os/connect/if_name.h"
#include "os/connect/ipv4_addr.h"
#include "os/connect/net_if_facts.h"

namespace mister::os::connect {

inline constexpr std::string_view kNetClassRoot{"/sys/class/net"};

struct NetProbePaths {
    TASTY_SEAT_EXEMPT(component);
    std::string_view net_class = kNetClassRoot;
    std::string_view route = "/proc/net/route";
    std::string_view resolv = "/etc/resolv.conf";
    std::string_view lease_dir = "/var/lib/dhcpcd";
};

[[nodiscard]] std::optional<Ipv4Addr> parse_default_gateway(
    std::string_view proc_net_route,
    const IfName& ifname
) noexcept;

[[nodiscard]] std::span<const Ipv4Addr> parse_resolv_conf(
    std::string_view text,
    std::span<Ipv4Addr> out
) noexcept;

struct DhcpLease {
    TASTY_SEAT_EXEMPT(component);
    Ipv4Addr address{};
    std::optional<std::chrono::seconds> lease_time{};
};

[[nodiscard]] std::optional<DhcpLease> parse_dhcp_lease(std::span<const std::byte> file) noexcept;

[[nodiscard]] Ex<std::span<const NetIfFacts>> read_interfaces(
    const NetProbePaths& paths,
    std::span<NetIfFacts> out
) noexcept;
[[nodiscard]] std::span<const Ipv4Addr> read_dns(
    const NetProbePaths& paths,
    std::span<Ipv4Addr> out
) noexcept;
[[nodiscard]] Ex<HostName> read_host_name() noexcept;

}
