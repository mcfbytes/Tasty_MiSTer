// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::hal {

enum class FabricAccess : std::uint8_t { Unsourced, Always, Proven };

}
