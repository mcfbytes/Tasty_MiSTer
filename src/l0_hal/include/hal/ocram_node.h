// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "hal/ocram_decl.h"
#include "hal/phys_region.h"

namespace mister::hal {

enum class OcramMapPath : std::uint8_t { NodeThenDevMem, NodeOnly };

struct OcramNode {
    OcramDecl decl{};
    OcramMapPath path = OcramMapPath::NodeOnly;

    [[nodiscard]] constexpr const PhysRegion& region() const noexcept { return decl.region; }

    [[nodiscard]] constexpr bool none() const noexcept { return decl.region.len == 0; }
};

}
