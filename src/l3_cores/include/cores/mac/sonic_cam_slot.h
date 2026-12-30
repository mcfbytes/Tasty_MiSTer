// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

#include "cores/mac/sonic_word.h"

namespace mister::cores::mac {

struct SonicCamSlot {
    static constexpr std::size_t kCount = 16;

    std::uint8_t v = 0;

    [[nodiscard]] static constexpr SonicCamSlot of(SonicWord entry) noexcept {
        return SonicCamSlot{static_cast<std::uint8_t>(entry.v % kCount)};
    }

    friend constexpr bool operator==(SonicCamSlot, SonicCamSlot) = default;
};

}
