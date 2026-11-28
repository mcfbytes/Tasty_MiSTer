// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/fabric_reachable.h"

namespace mister::hal {

class FabricWitness {
protected:
    [[nodiscard]] static FabricReachable mint_() noexcept { return FabricReachable{}; }

    FabricWitness() = default;
    FabricWitness(const FabricWitness&) = default;
    FabricWitness& operator=(const FabricWitness&) = default;
    ~FabricWitness() = default;
};

}
