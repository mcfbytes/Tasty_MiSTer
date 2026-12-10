// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <span>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/connect/host_name.h"
#include "os/connect/ipv4_addr.h"
#include "os/connect/net_detail.h"
#include "os/connect/net_if_facts.h"

namespace mister::svc::connect {

struct NetProbe {
    TASTY_SEAT_EXEMPT(component);
    os::connect::NetProbePaths paths{};

    [[nodiscard]] Ex<std::span<const os::connect::NetIfFacts>> interfaces(
        std::span<os::connect::NetIfFacts> out
    ) const noexcept {
        return os::connect::read_interfaces(paths, out);
    }

    [[nodiscard]] std::span<const os::connect::Ipv4Addr> resolvers(
        std::span<os::connect::Ipv4Addr> out
    ) const noexcept {
        return os::connect::read_dns(paths, out);
    }

    [[nodiscard]] Ex<os::connect::HostName> host_name() const noexcept {
        return os::connect::read_host_name();
    }
};

}
