// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <concepts>
#include <cstdint>

namespace mister::hal {

struct ChunkBytes {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr std::uint32_t bytes() const noexcept { return v; }

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    template <std::integral Word>
    [[nodiscard]] constexpr Word clamped(ChunkBytes lo, ChunkBytes hi) const noexcept {
        if (v < lo.v)
            return static_cast<Word>(lo.v);
        if (v > hi.v)
            return static_cast<Word>(hi.v);
        return static_cast<Word>(v);
    }

    friend constexpr bool operator==(ChunkBytes, ChunkBytes) = default;
    friend constexpr auto operator<=>(ChunkBytes, ChunkBytes) = default;
};

}
