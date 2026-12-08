// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>

#include "infra/affine.h"
#include "infra/decimal_text.h"
#include "svc/config/setting_step.h"

namespace mister::svc {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;
using ::mister::infra::affine::operator+=;
using ::mister::infra::affine::operator-=;

struct SettingNumber {
    std::int32_t v = 0;
    using affine_count = SettingStep;

    [[nodiscard]] static constexpr std::optional<SettingNumber> of_wide(std::int64_t n) noexcept {
        if (n < std::numeric_limits<std::int32_t>::min()
            || n > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
        return SettingNumber{static_cast<std::int32_t>(n)};
    }

    template <std::integral I>
    [[nodiscard]] static constexpr SettingNumber saturated(I n) noexcept {
        constexpr std::int32_t kLow = std::numeric_limits<std::int32_t>::min();
        constexpr std::int32_t kHigh = std::numeric_limits<std::int32_t>::max();
        if (std::cmp_less(n, kLow))
            return SettingNumber{kLow};
        if (std::cmp_greater(n, kHigh))
            return SettingNumber{kHigh};
        return SettingNumber{static_cast<std::int32_t>(n)};
    }

    template <class E>
        requires std::is_enum_v<E>
    [[nodiscard]] static constexpr SettingNumber of_enum(E e) noexcept {
        return saturated(std::to_underlying(e));
    }

    [[nodiscard]] static SettingNumber of_units(float units) noexcept {
        return saturated(std::llround(units * static_cast<float>(kTenthsPerUnit)));
    }

    [[nodiscard]] constexpr std::int64_t wide() const noexcept { return v; }

    [[nodiscard]] constexpr infra::DecimalText decimal_text() const noexcept {
        return infra::DecimalText{v};
    }

    [[nodiscard]] constexpr std::uint32_t hex_bits() const noexcept {
        return std::bit_cast<std::uint32_t>(v);
    }

    [[nodiscard]] constexpr std::int32_t whole_units() const noexcept { return v / kTenthsPerUnit; }

    [[nodiscard]] constexpr std::int32_t tenth_digit() const noexcept {
        return (v < 0 ? -v : v) % kTenthsPerUnit;
    }

    [[nodiscard]] constexpr bool negative() const noexcept { return v < 0; }

    [[nodiscard]] constexpr std::optional<std::uint8_t> byte() const noexcept {
        if (v < 0 || v > std::numeric_limits<std::uint8_t>::max())
            return std::nullopt;
        return static_cast<std::uint8_t>(v);
    }

    [[nodiscard]] constexpr std::optional<std::uint16_t> id16() const noexcept {
        if (v < 0 || v > std::numeric_limits<std::uint16_t>::max())
            return std::nullopt;
        return static_cast<std::uint16_t>(v);
    }

    [[nodiscard]] constexpr std::size_t count() const noexcept {
        return v < 0 ? 0 : static_cast<std::size_t>(v);
    }

    static constexpr std::int32_t kTenthsPerUnit = 10;

    friend constexpr bool operator==(SettingNumber, SettingNumber) = default;
    friend constexpr auto operator<=>(SettingNumber, SettingNumber) = default;
};

}
