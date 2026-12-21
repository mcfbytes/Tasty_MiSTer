// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/tally.h"

namespace mister::cores::neogeo {

struct WalkTally {
    infra::Tally skipped{};
    std::uint32_t config = 0;
};

}
