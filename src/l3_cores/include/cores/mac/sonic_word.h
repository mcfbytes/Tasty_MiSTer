// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/byte_count.h"
#include "infra/endian.h"

namespace mister::cores::mac {

struct SonicWord {
    std::uint16_t v = 0;

    [[nodiscard]] static constexpr SonicWord of_be(
        std::span<const std::byte, sizeof(std::uint16_t)> b
    ) noexcept {
        return SonicWord{infra::load_be<std::uint16_t>(b)};
    }

    constexpr void store_be(std::span<std::byte, sizeof(std::uint16_t)> out) const noexcept {
        infra::store_be<std::uint16_t>(out, v);
    }

    [[nodiscard]] constexpr std::byte low_byte() const noexcept { return std::byte(v & 0xFFu); }

    [[nodiscard]] constexpr std::byte high_byte() const noexcept { return std::byte(v >> 8); }

    [[nodiscard]] constexpr bool intersects(SonicWord mask) const noexcept {
        return (v & mask.v) != 0u;
    }

    [[nodiscard]] constexpr bool zero() const noexcept { return v == 0u; }

    [[nodiscard]] constexpr SonicWord masked(SonicWord mask) const noexcept {
        return SonicWord{static_cast<std::uint16_t>(v & mask.v)};
    }

    [[nodiscard]] constexpr SonicWord with(SonicWord bits) const noexcept {
        return SonicWord{static_cast<std::uint16_t>(v | bits.v)};
    }

    [[nodiscard]] constexpr SonicWord without(SonicWord bits) const noexcept {
        return SonicWord{static_cast<std::uint16_t>(v & ~bits.v)};
    }

    [[nodiscard]] constexpr SonicWord inverted() const noexcept {
        return SonicWord{static_cast<std::uint16_t>(~v)};
    }

    [[nodiscard]] constexpr SonicWord advanced(infra::ByteCount n) const noexcept {
        return SonicWord{static_cast<std::uint16_t>(v + n.v)};
    }

    [[nodiscard]] constexpr SonicWord less_one() const noexcept {
        return SonicWord{static_cast<std::uint16_t>(v - 1u)};
    }

    [[nodiscard]] constexpr SonicWord next_bit() const noexcept {
        return SonicWord{static_cast<std::uint16_t>(v << 1)};
    }

    [[nodiscard]] constexpr infra::ByteCount bytes() const noexcept { return infra::ByteCount{v}; }

    [[nodiscard]] static constexpr SonicWord of_length(infra::ByteCount n) noexcept {
        return SonicWord{static_cast<std::uint16_t>(n.v)};
    }

    friend constexpr bool operator==(SonicWord, SonicWord) = default;
};

static_assert(sizeof(SonicWord) == 2);

}
