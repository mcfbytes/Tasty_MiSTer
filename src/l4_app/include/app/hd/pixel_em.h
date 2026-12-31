// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <bit>
#include <cstdint>

#include "app/hd/hd_px.h"

namespace mister::app::hd {

struct PixelEm {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr bool is_vector() const noexcept { return v == 0; }

    [[nodiscard]] constexpr bool is_drawable() const noexcept {
        constexpr std::uint8_t kLargest = 16;
        return is_vector() || (v <= kLargest && std::has_single_bit(v));
    }

    [[nodiscard]] constexpr HdPx smallest_type() const noexcept { return HdPx{v}; }

    [[nodiscard]] constexpr HdPx font_pixel_at(HdPx size) const noexcept {
        return size / std::int32_t{v};
    }

    friend constexpr bool operator==(PixelEm, PixelEm) = default;
};

}
