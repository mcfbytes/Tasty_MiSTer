// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <compare>
#include <concepts>
#include <cstdint>

#include "app/hd/icon_edge.h"
#include "app/output_pixels.h"
#include "app/ratio.h"
#include "app/types.h"
#include "infra/affine.h"
#include "infra/byte_count.h"

namespace mister::app::hd {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;
using ::mister::infra::affine::operator*;
using ::mister::infra::affine::operator/;
using ::mister::infra::affine::operator+=;
using ::mister::infra::affine::operator-=;

struct HdPx {
    std::int32_t v = 0;
    using affine_count = HdPx;

    template <std::integral I>
    [[nodiscard]] static constexpr HdPx of(I n) noexcept {
        return HdPx{static_cast<std::int32_t>(n)};
    }

    [[nodiscard]] static constexpr HdPx of(OutputPixels n) noexcept {
        return HdPx{n.count<std::int32_t>()};
    }

    [[nodiscard]] static constexpr HdPx of(IconEdge n) noexcept { return HdPx{n.v}; }

    [[nodiscard]] static constexpr HdPx spanning(RowExtent rows) noexcept {
        return HdPx{rows.over(0)};
    }

    [[nodiscard]] constexpr RowPitch pitch() const noexcept { return RowPitch{v}; }

    [[nodiscard]] constexpr HdPx grown_by(RowExtent rows) const noexcept {
        return HdPx{rows.over(v)};
    }

    [[nodiscard]] constexpr HdPx shrunk_by(RowExtent rows) const noexcept {
        return HdPx{rows.under(v)};
    }

    [[nodiscard]] constexpr HdPx shared_over(RowExtent units) const noexcept {
        return HdPx{units.share_of(v)};
    }

    [[nodiscard]] constexpr Ratio over(HdPx base) const noexcept {
        return Ratio{.num = Ratio::Term::of(v), .den = Ratio::Term::of(base.v)};
    }

    [[nodiscard]] constexpr HdPx scaled(Ratio r) const noexcept {
        return HdPx{static_cast<std::int32_t>(r.applied_rounded<std::int32_t, std::int64_t>(v))};
    }

    [[nodiscard]] constexpr HdPx scaled_down(Ratio r) const noexcept {
        return HdPx{static_cast<std::int32_t>(r.applied_to<std::int32_t, std::int64_t>(v))};
    }

    [[nodiscard]] constexpr HdPx nearest_multiple(HdPx grid) const noexcept {
        constexpr std::int32_t kHalves = 2;
        const std::int32_t past = kHalves * (v % grid.v) > grid.v ? 1 : 0;
        return HdPx{std::max<std::int32_t>(1, v / grid.v + past) * grid.v};
    }

    [[nodiscard]] constexpr HdPx up_to_multiple(HdPx grid) const noexcept {
        return HdPx{std::max<std::int32_t>(1, (v + grid.v - 1) / grid.v) * grid.v};
    }

    [[nodiscard]] constexpr HdPx down_to_multiple(HdPx grid) const noexcept {
        return HdPx{std::max<std::int32_t>(1, v / grid.v) * grid.v};
    }

    [[nodiscard]] constexpr infra::ByteCount letters(HdPx em, Ratio per_em) const noexcept {
        return infra::ByteCount::of(static_cast<std::uint64_t>(scaled_down(per_em).v / em.v));
    }

    [[nodiscard]] constexpr float as_length() const noexcept { return static_cast<float>(v); }

    friend constexpr bool operator==(HdPx, HdPx) = default;
    friend constexpr auto operator<=>(HdPx, HdPx) = default;
};

}
