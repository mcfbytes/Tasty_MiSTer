// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "hal/phys_region.h"

namespace mister::hal {

enum class MissedStopProof : std::uint8_t { LoadProceeds, LoadRefused };

struct OcramDecl {
    PhysRegion region{};
    std::string_view uio_name{};
    MissedStopProof missed_stop = MissedStopProof::LoadProceeds;
};

}
