// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <utility>

#include "infra/hex_text.h"

namespace mister::app {

enum class Mt32Synth : std::uint8_t {
    Munt = 0,
    FluidSynth = 1,
    NukedSc55 = 2,
    NukedMt32 = 3,
    NotSet = 0xFF,
};
enum class Mt32Rom : std::uint8_t { Mt32Old = 0, Mt32New = 1, Cm32l = 2 };

[[nodiscard]] constexpr std::byte operand_of(Mt32Synth synth) noexcept {
    return std::byte{std::to_underlying(synth)};
}

[[nodiscard]] constexpr std::byte operand_of(Mt32Rom rom) noexcept {
    return std::byte{std::to_underlying(rom)};
}

inline constexpr std::array
    kMt32Synths{Mt32Synth::Munt, Mt32Synth::FluidSynth, Mt32Synth::NukedSc55, Mt32Synth::NukedMt32};
inline constexpr std::array kMt32Roms{Mt32Rom::Mt32Old, Mt32Rom::Mt32New, Mt32Rom::Cm32l};

enum class Mt32Step : bool { Next, Back };

[[nodiscard]] constexpr Mt32Synth mt32_synth_of(std::byte byte) noexcept {
    for (const Mt32Synth synth : kMt32Synths)
        if (operand_of(synth) == byte)
            return synth;
    return Mt32Synth::NotSet;
}

template <class Choice, std::size_t N>
[[nodiscard]] constexpr Choice mt32_stepped(
    const std::array<Choice, N>& choices,
    Choice from,
    Mt32Step dir
) noexcept {
    const auto at = std::ranges::find(choices, from);
    if (dir == Mt32Step::Back)
        return at == choices.begin() || at == choices.end() ? choices.back() : *std::prev(at);
    return at == choices.end() || std::next(at) == choices.end() ? choices.front() : *std::next(at);
}

struct Mt32SoundFont {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr std::byte operand() const noexcept { return std::byte{v}; }

    [[nodiscard]] constexpr Mt32SoundFont stepped(Mt32Step dir) const noexcept {
        return Mt32SoundFont{static_cast<std::uint8_t>(dir == Mt32Step::Back ? v - 1 : v + 1)};
    }

    [[nodiscard]] infra::HexText text() const noexcept {
        return infra::HexText::zero_padded(v, infra::HexCase::Upper);
    }

    friend constexpr bool operator==(Mt32SoundFont, Mt32SoundFont) = default;
};

}
