// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <concepts>
#include <string>
#include <string_view>

#include "infra/decimal_text.h"

namespace mister::ui {

inline constexpr std::string_view kNone = "None";
inline constexpr std::string_view kUnknown = "Unknown";
inline constexpr std::string_view kOn = "On";
inline constexpr std::string_view kOff = "Off";
inline constexpr std::string_view kOf = " of ";

template <std::integral I>
[[nodiscard]] std::string digits(I n) {
    return std::string{infra::DecimalText{n}.view()};
}

}
