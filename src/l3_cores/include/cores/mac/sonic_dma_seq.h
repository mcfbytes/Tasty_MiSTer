// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "svc/nic_slot_word.h"

namespace mister::cores::mac {

enum class SonicDmaDirection : std::uint8_t { FromGuest = 0, ToGuest = 1 };

struct SonicDmaSeq {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr SonicDmaSeq of(svc::NicSlotWord w) noexcept {
        return SonicDmaSeq{static_cast<std::uint8_t>(w.v)};
    }

    [[nodiscard]] constexpr SonicDmaSeq next() const noexcept {
        return SonicDmaSeq{static_cast<std::uint8_t>(v == 0xFFu ? 1u : v + 1u)};
    }

    friend constexpr bool operator==(SonicDmaSeq, SonicDmaSeq) = default;
};

}
