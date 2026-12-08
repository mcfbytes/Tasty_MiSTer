// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>

namespace mister::app::hd {

struct IconEdge {
    std::int32_t v = 0;

    [[nodiscard]] constexpr float as_length() const noexcept { return static_cast<float>(v); }

    friend constexpr bool operator==(IconEdge, IconEdge) = default;
    friend constexpr auto operator<=>(IconEdge, IconEdge) = default;
};

}
