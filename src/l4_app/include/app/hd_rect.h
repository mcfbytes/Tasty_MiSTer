// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "os/screen_types.h"

namespace mister::app {

struct HdRect {
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t w = 0;
    std::int32_t h = 0;

    [[nodiscard]] constexpr bool is_empty() const noexcept { return w <= 0 || h <= 0; }

    [[nodiscard]] constexpr bool contains(const HdRect& o) const noexcept {
        if (is_empty() || o.is_empty())
            return false;
        const std::int64_t ox1 = std::int64_t{o.x} + o.w;
        const std::int64_t oy1 = std::int64_t{o.y} + o.h;
        return o.x >= x && o.y >= y && ox1 <= std::int64_t{x} + w && oy1 <= std::int64_t{y} + h;
    }

    [[nodiscard]] constexpr HdRect placed_in(const HdRect& panel) const noexcept {
        return HdRect{x + panel.x, y + panel.y, w, h};
    }

    [[nodiscard]] constexpr HdRect intersect(const HdRect& o) const noexcept {
        if (is_empty() || o.is_empty())
            return {};
        const std::int32_t x0 = x > o.x ? x : o.x;
        const std::int32_t y0 = y > o.y ? y : o.y;
        const std::int32_t x1 = (x + w) < (o.x + o.w) ? (x + w) : (o.x + o.w);
        const std::int32_t y1 = (y + h) < (o.y + o.h) ? (y + h) : (o.y + o.h);
        if (x1 <= x0 || y1 <= y0)
            return {};
        return HdRect{x0, y0, x1 - x0, y1 - y0};
    }

    [[nodiscard]] constexpr HdRect union_with(const HdRect& o) const noexcept {
        if (o.is_empty())
            return *this;
        if (is_empty())
            return o;
        const std::int32_t x0 = x < o.x ? x : o.x;
        const std::int32_t y0 = y < o.y ? y : o.y;
        const std::int32_t x1 = x + w > o.x + o.w ? x + w : o.x + o.w;
        const std::int32_t y1 = y + h > o.y + o.h ? y + h : o.y + o.h;
        return HdRect{x0, y0, x1 - x0, y1 - y0};
    }

    [[nodiscard]] constexpr os::ScreenColumn left() const noexcept {
        return os::ScreenColumn{x < 0 ? 0u : static_cast<std::uint32_t>(x)};
    }

    [[nodiscard]] constexpr os::ScreenLine top() const noexcept {
        return os::ScreenLine{y < 0 ? 0u : static_cast<std::uint32_t>(y)};
    }

    [[nodiscard]] constexpr os::ScreenColumns columns() const noexcept {
        return os::ScreenColumns{w < 0 ? 0u : static_cast<std::uint32_t>(w)};
    }

    [[nodiscard]] constexpr os::ScreenLines lines() const noexcept {
        return os::ScreenLines{h < 0 ? 0u : static_cast<std::uint32_t>(h)};
    }

    friend constexpr bool operator==(const HdRect&, const HdRect&) = default;
};

}
