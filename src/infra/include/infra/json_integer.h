// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <concepts>
#include <cstdint>
#include <optional>
#include <utility>

#include "infra/decimal_text.h"

namespace mister::infra {

struct JsonInteger {
    std::int64_t v = 0;

    template <std::integral T>
    [[nodiscard]] constexpr std::optional<T> to() const noexcept {
        if (!std::in_range<T>(v))
            return std::nullopt;
        return static_cast<T>(v);
    }

    [[nodiscard]] constexpr DecimalText text() const noexcept { return DecimalText{v}; }

    friend constexpr bool operator==(JsonInteger, JsonInteger) = default;
    friend constexpr auto operator<=>(JsonInteger, JsonInteger) = default;
};

inline constexpr JsonInteger kJsonMaxInteger{9007199254740991};
inline constexpr JsonInteger kJsonMinInteger{-9007199254740991};

}
