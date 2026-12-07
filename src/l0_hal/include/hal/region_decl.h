// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "hal/phys_region.h"

namespace mister::hal {

enum class ApertureSide : std::uint8_t { Inside, Below, OwnNode };

struct RegionDecl {
    PhysRegion region;
    ApertureSide side;
    std::string_view uio_name{};
};

}
