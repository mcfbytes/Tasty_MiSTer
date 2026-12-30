// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "cores/mac/sonic_word.h"
#include "svc/nic_slot_word.h"

namespace mister::cores::mac {

struct SonicQuad {
    static constexpr std::size_t kWords = 4;

    std::array<SonicWord, kWords> words{};

    [[nodiscard]] static constexpr SonicQuad of(svc::NicSlotWord slot) noexcept {
        SonicQuad quad{};
        for (std::size_t k = 0; k < kWords; ++k)
            quad.words[k] = SonicWord{static_cast<std::uint16_t>(slot.v >> (kWordBits * k))};
        return quad;
    }

    [[nodiscard]] constexpr svc::NicSlotWord word() const noexcept {
        std::uint64_t packed = 0;
        for (std::size_t k = 0; k < kWords; ++k)
            packed |= std::uint64_t{words[k].v} << (kWordBits * k);
        return svc::NicSlotWord{packed};
    }

    friend constexpr bool operator==(const SonicQuad&, const SonicQuad&) = default;

private:
    static constexpr std::size_t kWordBits = std::numeric_limits<std::uint16_t>::digits;
};

static_assert(SonicQuad::of(svc::NicSlotWord{0x0004'0003'0002'0001u}).words[3] == SonicWord{4});
static_assert(
    SonicQuad::of(svc::NicSlotWord{0x0004'0003'0002'0001u}).word()
    == svc::NicSlotWord{0x0004'0003'0002'0001u}
);

}
