// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>

#include "infra/seat.h"
#include "os/connect/if_name.h"
#include "os/connect/ipv4_addr.h"
#include "os/connect/ipv6_addr.h"
#include "os/connect/link_speed.h"
#include "os/connect/mac_addr.h"
#include "os/connect/prefix_len.h"

namespace mister::os::connect {

enum class NetIfKind : std::uint8_t { Wired, Wireless, Other };

enum class AddrSource : std::uint8_t { Unknown, Dhcp, Static };

struct NetIfFacts {
    TASTY_SEAT_EXEMPT(component);
    static constexpr std::size_t kIpv6PerIf = 2;

    IfName name{};
    NetIfKind kind = NetIfKind::Other;
    bool link_up = false;
    std::optional<LinkSpeed> speed{};
    std::optional<Ipv4Addr> ipv4{};
    std::optional<Ipv4Addr> last_ipv4{};
    std::optional<PrefixLen> ipv4_prefix{};
    std::array<std::optional<Ipv6Addr>, kIpv6PerIf> ipv6{};
    std::optional<MacAddr> mac{};
    std::optional<Ipv4Addr> gateway{};
    AddrSource source = AddrSource::Unknown;
    std::optional<std::chrono::seconds> lease_left{};

    void add_ipv4(Ipv4Addr addr) noexcept {
        if (!ipv4)
            ipv4 = addr;
        if (!addr.is_link_local())
            last_ipv4 = addr;
    }

    friend bool operator==(const NetIfFacts&, const NetIfFacts&) = default;
};

static_assert(std::is_trivially_copyable_v<NetIfFacts>);

}
