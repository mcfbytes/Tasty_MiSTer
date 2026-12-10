// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "hal/fact.h"
#include "hal/unmeasured.h"

namespace mister::hal {

enum class ScalerFilters : std::uint8_t { Absent, Taken };

struct ScalerDecl {
    Fact<ScalerFilters> filters{kUnmeasured};
};

}
