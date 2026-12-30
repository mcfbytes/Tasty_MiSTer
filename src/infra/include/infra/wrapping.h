// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <concepts>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace mister::infra {

template <class T>
concept WrapRep = std::unsigned_integral<T>
    && !std::same_as<T, bool>
    && !std::same_as<T, char>
    && !std::same_as<T, char8_t>
    && !std::same_as<T, char16_t>
    && !std::same_as<T, char32_t>
    && !std::same_as<T, wchar_t>;

template <WrapRep T>
using WrapWord = std::common_type_t<T, unsigned>;

template <WrapRep T>
[[nodiscard]] constexpr T wrapping_add(T a, T b) noexcept {
    return static_cast<T>(static_cast<WrapWord<T>>(a) + static_cast<WrapWord<T>>(b));
}

template <WrapRep T>
[[nodiscard]] constexpr T wrapping_sub(T a, T b) noexcept {
    return static_cast<T>(static_cast<WrapWord<T>>(a) - static_cast<WrapWord<T>>(b));
}

template <WrapRep T>
[[nodiscard]] constexpr T wrapping_mul(T a, T b) noexcept {
    return static_cast<T>(static_cast<WrapWord<T>>(a) * static_cast<WrapWord<T>>(b));
}

template <WrapRep T>
[[nodiscard]] constexpr T wrapping_neg(T a) noexcept {
    return static_cast<T>(WrapWord<T>{0} - static_cast<WrapWord<T>>(a));
}

namespace detail {

template <WrapRep T>
[[nodiscard]] consteval bool wraps_at_top() noexcept {
    constexpr T kTop = std::numeric_limits<T>::max();
    return wrapping_add(kTop, T{1}) == T{0}
    && wrapping_sub(T{0}, T{1}) == kTop
        && wrapping_mul(kTop, kTop) == T{1}
    && wrapping_neg(T{1}) == kTop;
}

static_assert(wraps_at_top<std::uint8_t>());
static_assert(wraps_at_top<std::uint16_t>());
static_assert(wraps_at_top<std::uint32_t>());
static_assert(wraps_at_top<std::uint64_t>());

}

}
