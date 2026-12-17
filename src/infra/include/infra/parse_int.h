// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

#include "infra/ascii.h"

namespace mister::infra {

enum class Radix : std::uint8_t { Binary = 2, Octal = 8, Decimal = 10, Hex = 16 };

template <class T>
    requires std::is_integral_v<T> && (!std::is_same_v<T, bool>)
[[nodiscard]] constexpr std::optional<T> parse_int(std::string_view s, int base = 10) noexcept {
    if (s.empty())
        return std::nullopt;
    T v{};
    const char* const last = s.data() + s.size();
    const auto [p, ec] = std::from_chars(s.data(), last, v, base);
    if (ec != std::errc{} || p != last)
        return std::nullopt;
    return v;
}

template <class T>
    requires std::is_integral_v<T> && (!std::is_same_v<T, bool>)
[[nodiscard]] constexpr std::optional<T> parse_int(std::string_view s, Radix radix) noexcept {
    return parse_int<T>(s, std::to_underlying(radix));
}

[[nodiscard]] constexpr std::optional<std::uint8_t> digit_value(char c, Radix radix) noexcept {
    constexpr std::string_view kDigits = "0123456789abcdef";
    std::uint8_t value = 0;
    for (const char digit : kDigits.substr(0, std::to_underlying(radix))) {
        if (ascii_lower(c) == digit)
            return value;
        ++value;
    }
    return std::nullopt;
}

static_assert(
    digit_value('7', Radix::Octal) == 7
    && !digit_value('8', Radix::Octal)
    && digit_value('f', Radix::Hex) == 15
    && digit_value('F', Radix::Hex) == 15
    && !digit_value('g', Radix::Hex)
    && !digit_value('a', Radix::Decimal)
    && digit_value('1', Radix::Binary) == 1
    && !digit_value('2', Radix::Binary)
);

[[nodiscard]] constexpr std::string_view trim_line_end(std::string_view s) noexcept {
    while (!s.empty()
           && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) {
        s.remove_suffix(1);
    }
    return s;
}

}
