// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <net/if.h>

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace mister::os::detail {

[[nodiscard]] inline ::ifreq request_for(std::string_view name) noexcept {
    ::ifreq request{};
    const std::size_t n = std::min(name.size(), std::size_t{IFNAMSIZ - 1});
    std::copy_n(name.begin(), n, request.ifr_name);
    return request;
}

}
