// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "hal/pll_payload.h"

namespace mister::hal {

enum class PllReg : std::uint32_t {
    M = 4,
    N = 3,
    C = 5,
    ChargePump = 9,
    Bandwidth = 8,
    K = 7,
};

[[nodiscard]] constexpr std::uint32_t pll_reg_word(PllReg r) noexcept {
    return static_cast<std::uint32_t>(r);
}

[[nodiscard]] constexpr PllReg pll_reg_of(PllPayload word) noexcept {
    return static_cast<PllReg>(word.v);
}

struct PllWrite {
    PllReg selector{};
    PllPayload payload{};

    friend constexpr bool operator==(const PllWrite&, const PllWrite&) = default;
};

struct PllSettings {
    PllPayload m{};
    PllPayload n{};
    PllPayload c{};
    PllPayload k{};
};

struct PllBlock {
    static constexpr std::size_t kWrites = 6;

    static constexpr std::size_t kWordsPerWrite = 2;
    static constexpr std::size_t kItemWords = kWrites * kWordsPerWrite;

    std::array<PllWrite, kWrites> writes{};

    [[nodiscard]] static constexpr PllBlock of(const PllSettings& s) noexcept {
        return PllBlock{
            .writes = {
                PllWrite{PllReg::M, s.m},
                PllWrite{PllReg::N, s.n},
                PllWrite{PllReg::C, s.c},
                PllWrite{PllReg::ChargePump, kPllChargePumpValue},
                PllWrite{PllReg::Bandwidth, kPllBandwidthValue},
                PllWrite{PllReg::K, s.k}
            }
        };
    }

    [[nodiscard]] static constexpr PllBlock from_item_words(
        std::span<const std::uint32_t, kItemWords> words
    ) noexcept {
        PllBlock b{};
        for (std::size_t w = 0; w < kWrites; ++w) {
            b.writes[w].selector = pll_reg_of(PllPayload{words[w * kWordsPerWrite]});
            b.writes[w].payload = PllPayload{words[w * kWordsPerWrite + 1]};
        }
        return b;
    }

    friend constexpr bool operator==(const PllBlock&, const PllBlock&) = default;
};

}
