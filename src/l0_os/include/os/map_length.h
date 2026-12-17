// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/affine.h"

namespace mister::os {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;
using ::mister::infra::affine::operator*;
using ::mister::infra::affine::operator/;
using ::mister::infra::affine::operator+=;
using ::mister::infra::affine::operator-=;

class MmioRegion;

struct MapLength {
    std::size_t v = 0;
    using affine_count = MapLength;

    [[nodiscard]] constexpr std::size_t bytes() const noexcept { return v; }

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    [[nodiscard]] constexpr bool holds_whole(MapLength unit) const noexcept {
        return !unit.empty() && v >= unit.v && v % unit.v == 0;
    }

    void release(const volatile void* base) const noexcept;

    [[nodiscard]] std::span<std::byte> plain_bytes(void* base) const noexcept;

    [[nodiscard]] constexpr std::optional<MapLength> less(MapLength head) const noexcept {
        return infra::affine::checked_sub(*this, head);
    }

    template <class Byte>
        requires(sizeof(Byte) == 1)
    [[nodiscard]] constexpr Byte* into(Byte* base) const noexcept {
        return base + v;
    }

    template <class Byte>
        requires(sizeof(Byte) == 1)
    [[nodiscard]] constexpr std::span<Byte> over(Byte* base) const noexcept {
        return std::span<Byte>{base, v};
    }

    [[nodiscard]] constexpr std::size_t capped(std::size_t len) const noexcept {
        return v < len ? v : len;
    }

    friend constexpr bool operator==(MapLength, MapLength) = default;
    friend constexpr auto operator<=>(MapLength, MapLength) = default;

private:
    friend class MmioRegion;

    [[nodiscard]] void* map_shared(int prot, int fd, std::int64_t file_offset) const noexcept;
};

}
