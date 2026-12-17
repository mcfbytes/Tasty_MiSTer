// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "proto/types.h"

namespace mister::proto {

struct SectorFloor {
    BlockSize size{};

    [[nodiscard]] static constexpr SectorFloor at(BlockSize block) noexcept {
        return SectorFloor{block};
    }

    [[nodiscard]] constexpr bool is_sector(std::uint32_t phase_bytes) const noexcept {
        return size.reached_by(phase_bytes);
    }
};

}
