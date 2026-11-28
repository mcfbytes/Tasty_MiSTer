// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>

namespace mister::os {

struct LineBytes;

struct ScreenColumns {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr LineBytes packed_xrgb_line() const noexcept;
    friend constexpr bool operator==(ScreenColumns, ScreenColumns) = default;
    friend constexpr auto operator<=>(ScreenColumns, ScreenColumns) = default;
};

struct ScreenLines {
    std::uint32_t v = 0;
    friend constexpr bool operator==(ScreenLines, ScreenLines) = default;
    friend constexpr auto operator<=>(ScreenLines, ScreenLines) = default;
};

struct LineBytes {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr bool on_grid(LineBytes grid) const noexcept {
        return grid.v != 0u && v % grid.v == 0u;
    }

    friend constexpr bool operator==(LineBytes, LineBytes) = default;
    friend constexpr auto operator<=>(LineBytes, LineBytes) = default;
};

constexpr LineBytes ScreenColumns::packed_xrgb_line() const noexcept {
    constexpr std::uint32_t kXrgbBytes = 4;
    return LineBytes{v * kXrgbBytes};
}

}
