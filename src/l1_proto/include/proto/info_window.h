// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "hal/types.h"
#include "proto/types.h"

namespace mister::proto {

inline constexpr OsdColCount kInfoMaxWidth{32};
inline constexpr OsdRowCount kInfoMaxHeight{16};
inline constexpr OsdCol kInfoOriginX{20};
inline constexpr OsdRow kInfoWindowY{10};

inline constexpr std::size_t kInfoTextCols = 30;

struct InfoWindow {
    OsdCol x{};
    OsdRow y{};
    OsdColCount width{};
    OsdRowCount height{};

    [[nodiscard]] constexpr bool empty() const noexcept {
        return width == OsdColCount{} || height == OsdRowCount{};
    }

    [[nodiscard]] constexpr std::array<hal::LinkWord, 4> wire_words() const noexcept {
        return {x.wire_word(), y.wire_word(), width.wire_word(), height.wire_word()};
    }

    friend constexpr bool operator==(InfoWindow, InfoWindow) = default;
};

[[nodiscard]] inline std::string wrapped_for_info(std::string_view text) {
    std::string out;
    while (true) {
        const std::size_t end = text.find('\n');
        std::string_view row = text.substr(0, end);
        while (row.size() > kInfoTextCols) {
            const std::size_t space = row.rfind(' ', kInfoTextCols);
            const bool at_space = space != std::string_view::npos && space != 0;
            const std::size_t cut = at_space ? space : kInfoTextCols;
            out.append(row.substr(0, cut));
            out.push_back('\n');
            row.remove_prefix(at_space ? cut + 1 : cut);
        }
        out.append(row);
        if (end == std::string_view::npos)
            return out;
        out.push_back('\n');
        text.remove_prefix(end + 1);
    }
}

[[nodiscard]] inline InfoWindow info_window_for(std::string_view message) noexcept {
    std::uint16_t max_width = 0;
    std::uint16_t row = 1;
    std::uint16_t col = 1;
    for (const char c : message) {
        if (c == 0x0D)
            continue;
        if (c == 0x0A) {
            col = 1;
            ++row;
            continue;
        }
        ++col;
        if (col > max_width)
            max_width = col;
    }
    InfoWindow w{};
    w.x = kInfoOriginX;
    w.y = kInfoWindowY;
    w.width = OsdColCount::saturating(max_width + 1u);
    if (w.width > kInfoMaxWidth)
        w.width = kInfoMaxWidth;
    w.height = OsdRowCount::saturating(row + 2u);
    if (w.height > kInfoMaxHeight)
        w.height = kInfoMaxHeight;
    return w;
}

}
