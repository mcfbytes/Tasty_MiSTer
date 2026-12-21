// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

#include "infra/indexed_array.h"
#include "infra/message_sum.h"
#include "proto/types.h"

namespace mister::svc {

enum class NicLink : std::uint8_t { Off, Eth0, Eth1, Macvlan, Tap, kCount };

inline constexpr std::array
    kNicLinks{NicLink::Off, NicLink::Eth0, NicLink::Eth1, NicLink::Macvlan, NicLink::Tap};

consteval bool nic_links_in_stored_order() {
    if (kNicLinks.size() != infra::ordinal(NicLink::kCount))
        return false;
    for (std::size_t i = 0; i < kNicLinks.size(); ++i)
        if (infra::ordinal(kNicLinks[i]) != i)
            return false;
    return true;
}

static_assert(nic_links_in_stored_order(), "kNicLinks: link i at place i, the stored byte");

[[nodiscard]] constexpr NicLink nic_link_at(proto::FieldValue place) noexcept {
    if (!place.within(proto::FieldCount::saturating(kNicLinks.size())))
        return NicLink::Off;
    return infra::at_index(kNicLinks, place);
}

[[nodiscard]] constexpr NicLink nic_link_of(std::byte stored) noexcept {
    const auto n = std::to_integer<std::size_t>(stored);
    return n < std::to_underlying(NicLink::kCount) ? static_cast<NicLink>(n) : NicLink::Off;
}

[[nodiscard]] constexpr std::byte nic_link_byte(NicLink link) noexcept {
    return std::byte{std::to_underlying(link)};
}

[[nodiscard]] constexpr std::string_view nic_link_name(NicLink link) noexcept {
    switch (link) {
        case NicLink::Off:
            return "Off";
        case NicLink::Eth0:
            return "eth0";
        case NicLink::Eth1:
            return "eth1";
        case NicLink::Macvlan:
            return "macvlan";
        case NicLink::Tap:
            return "tap0";
        case NicLink::kCount:
            break;
    }
    return "Off";
}

}
