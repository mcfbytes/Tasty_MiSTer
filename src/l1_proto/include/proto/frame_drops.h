// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/decimal_text.h"
#include "infra/seat.h"
#include "infra/wrapping.h"

namespace mister::proto {

struct FrameDrops {
    TASTY_SEAT_EXEMPT(component);

    std::uint32_t v = 0;

    constexpr void add() noexcept { v = infra::wrapping_add(v, 1u); }

    constexpr void add(FrameDrops more) noexcept { v = infra::wrapping_add(v, more.v); }

    [[nodiscard]] constexpr FrameDrops since(FrameDrops earlier) const noexcept {
        return FrameDrops{infra::wrapping_sub(v, earlier.v)};
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(FrameDrops, FrameDrops) = default;
};

}
