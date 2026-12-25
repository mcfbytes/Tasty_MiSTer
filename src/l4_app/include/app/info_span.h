// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <span>

#include "app/output_pixels.h"
#include "infra/affine.h"
#include "proto/types.h"

namespace mister::app {

struct InfoSpan {
    std::uint32_t v = 0;
    using affine_count = InfoSpan;

    [[nodiscard]] static constexpr InfoSpan across(OutputPixels clocks) noexcept {
        constexpr std::uint32_t kPixelShift = 9;
        const std::uint32_t pixel = clocks.v >> kPixelShift;
        return InfoSpan{pixel > 1 ? clocks.v / pixel : clocks.v};
    }

    [[nodiscard]] static constexpr InfoSpan down(OutputPixels lines) noexcept {
        constexpr std::array<std::uint32_t, 4> kBandEdges{320, 640, 960, 1280};
        std::uint32_t band = 1;
        for (const std::uint32_t edge : kBandEdges) {
            if (lines.v >= edge)
                ++band;
        }
        return InfoSpan{lines.v / band};
    }

    [[nodiscard]] static constexpr InfoSpan of(proto::OsdColCount cells) noexcept {
        constexpr std::uint32_t kCellPixels = 8;
        return InfoSpan{cells.v * kCellPixels};
    }

    [[nodiscard]] static constexpr InfoSpan of(proto::OsdRowCount rows) noexcept {
        constexpr std::uint32_t kRowPixels = 8;
        return InfoSpan{rows.v * kRowPixels};
    }

    template <class T, std::size_t N>
    [[nodiscard]] constexpr std::span<T> first_of(std::span<T, N> strip) const noexcept {
        return strip.first(std::min<std::size_t>(v, strip.size()));
    }

    template <class T, std::size_t N>
    [[nodiscard]] constexpr std::span<T> past(std::span<T, N> strip) const noexcept {
        return strip.subspan(first_of(strip).size());
    }

    [[nodiscard]] constexpr proto::OsdCol as_x() const noexcept { return proto::OsdCol{v}; }

    [[nodiscard]] constexpr proto::OsdRow as_y() const noexcept { return proto::OsdRow{v}; }

    friend constexpr bool operator==(InfoSpan, InfoSpan) = default;
    friend constexpr auto operator<=>(InfoSpan, InfoSpan) = default;
};

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;

}
