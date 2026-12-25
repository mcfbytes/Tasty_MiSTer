// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "infra/seat.h"

namespace mister::fw {

struct ApiPaths {
    TASTY_SEAT_EXEMPT(component);

    static constexpr std::string_view kSocket{"/run/MiSTer/api.sock"};

    std::string_view socket = kSocket;
};

}
