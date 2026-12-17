// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <concepts>
#include <cstdint>

#include "infra/affine.h"
#include "infra/byte_count.h"

namespace mister::os {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;

struct LineBytes;

struct ScreenColumns {
    std::uint32_t v = 0;
    using affine_count = ScreenColumns;

    [[nodiscard]] constexpr LineBytes packed_xrgb_line() const noexcept;

    [[nodiscard]] constexpr LineBytes packed_line(infra::ByteCount pixel_bytes) const noexcept;
    friend constexpr bool operator==(ScreenColumns, ScreenColumns) = default;
    friend constexpr auto operator<=>(ScreenColumns, ScreenColumns) = default;
};

struct ScreenLines {
    std::uint32_t v = 0;
    using affine_count = ScreenLines;
    friend constexpr bool operator==(ScreenLines, ScreenLines) = default;
    friend constexpr auto operator<=>(ScreenLines, ScreenLines) = default;
};

struct ScreenColumn {
    std::uint32_t v = 0;
    using affine_count = ScreenColumns;

    [[nodiscard]] constexpr ScreenColumn last_of(ScreenColumns n) const noexcept {
        return *this + n - ScreenColumns{1};
    }

    friend constexpr bool operator==(ScreenColumn, ScreenColumn) = default;
    friend constexpr auto operator<=>(ScreenColumn, ScreenColumn) = default;
};

struct ScreenLine {
    std::uint32_t v = 0;
    using affine_count = ScreenLines;

    [[nodiscard]] constexpr ScreenLine last_of(ScreenLines n) const noexcept {
        return *this + n - ScreenLines{1};
    }

    friend constexpr bool operator==(ScreenLine, ScreenLine) = default;
    friend constexpr auto operator<=>(ScreenLine, ScreenLine) = default;
};

struct LineBytes {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr bool on_grid(LineBytes grid) const noexcept {
        return grid.v != 0u && v % grid.v == 0u;
    }

    friend constexpr bool operator==(LineBytes, LineBytes) = default;
    friend constexpr auto operator<=>(LineBytes, LineBytes) = default;
};

template <class M>
concept ScreenMeasure = std::same_as<M, ScreenColumns>
    || std::same_as<M, ScreenLines>
    || std::same_as<M, ScreenColumn>
    || std::same_as<M, ScreenLine>
    || std::same_as<M, LineBytes>;

constexpr LineBytes ScreenColumns::packed_xrgb_line() const noexcept {
    constexpr infra::ByteCount kXrgbBytes{4};
    return packed_line(kXrgbBytes);
}

constexpr LineBytes ScreenColumns::packed_line(infra::ByteCount pixel_bytes) const noexcept {
    return LineBytes{v * static_cast<std::uint32_t>(pixel_bytes.v)};
}

}
