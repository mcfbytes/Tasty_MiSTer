// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

#include "infra/decimal_text.h"

namespace mister::svc {

struct IniLineNo {
    std::uint16_t v = 0;

    [[nodiscard]] static constexpr std::optional<IniLineNo> of_index(std::size_t index) noexcept;

    [[nodiscard]] constexpr bool none() const noexcept { return v == 0; }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(IniLineNo, IniLineNo) = default;
};

inline constexpr IniLineNo kLastIniLine{std::numeric_limits<std::uint16_t>::max()};

constexpr std::optional<IniLineNo> IniLineNo::of_index(std::size_t index) noexcept {
    if (index >= kLastIniLine.v)
        return std::nullopt;
    return IniLineNo{static_cast<std::uint16_t>(index + 1u)};
}

}
