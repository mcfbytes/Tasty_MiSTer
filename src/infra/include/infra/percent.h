// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <concepts>
#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>

#include "infra/decimal_text.h"
#include "infra/json_out.h"
#include "infra/seat.h"

namespace mister::infra {

class Percent {
    TASTY_SEAT_EXEMPT(component);
    static constexpr std::uint8_t kFullWord = 100;

public:
    struct Whole {
        std::uint64_t v = 0;
    };

    struct Spans {
        std::chrono::nanoseconds part{};
        std::chrono::nanoseconds whole{};
    };

    static const Percent kFull;

    constexpr Percent() noexcept = default;

    [[nodiscard]] static constexpr std::optional<Percent> of(std::uint8_t pct) noexcept {
        if (pct > kFullWord)
            return std::nullopt;
        return Percent{pct};
    }

    template <std::integral I>
    [[nodiscard]] static constexpr Percent clamped(I pct) noexcept {
        if (std::cmp_less(pct, 0))
            return Percent{};
        if (std::cmp_greater_equal(pct, kFullWord))
            return Percent{kFullWord};
        return Percent{static_cast<std::uint8_t>(pct)};
    }

    [[nodiscard]] static constexpr Percent share(std::uint64_t part, Whole whole) noexcept {

        constexpr std::uint64_t kExactPart = std::numeric_limits<std::uint64_t>::max() / kFullWord;
        std::uint64_t denominator = whole.v;
        if (denominator == 0)
            return Percent{};
        if (part >= denominator)
            return Percent{kFullWord};

        while (part > kExactPart) {
            part >>= 1;
            denominator >>= 1;
        }
        const std::uint64_t pct = part * kFullWord / denominator;
        return Percent{static_cast<std::uint8_t>(pct < kFullWord ? pct : kFullWord - 1u)};
    }

    [[nodiscard]] static constexpr Percent share(Spans spans) noexcept {
        if (spans.part <= spans.part.zero() || spans.whole <= spans.whole.zero())
            return Percent{};
        return share(
            static_cast<std::uint64_t>(spans.part.count()),
            Whole{static_cast<std::uint64_t>(spans.whole.count())}
        );
    }

    template <std::integral T>
    [[nodiscard]] constexpr T part_of(T whole) const noexcept {
        const T full = static_cast<T>(kFullWord);
        const T pct = static_cast<T>(v);
        return static_cast<T>(whole / full * pct + whole % full * pct / full);
    }

    template <class Rep, class Period>
    [[nodiscard]] constexpr std::chrono::duration<Rep, Period> part_of(
        std::chrono::duration<Rep, Period> whole
    ) const noexcept {
        return std::chrono::duration<Rep, Period>{part_of(whole.count())};
    }

    template <std::unsigned_integral T>
    [[nodiscard]] constexpr T part_of_rounded(T whole) const noexcept {
        const T full = static_cast<T>(kFullWord);
        const T pct = static_cast<T>(v);
        const T half = static_cast<T>(kFullWord / 2u);
        return static_cast<T>(whole / full * pct + (whole % full * pct + half) / full);
    }

    template <std::unsigned_integral T>
    [[nodiscard]] constexpr T part_of_nested(Percent inner, T whole) const noexcept {
        constexpr std::uint64_t kFullSquared = std::uint64_t{kFullWord} * kFullWord;
        const std::uint64_t both = std::uint64_t{v} * inner.v;
        const std::uint64_t w = whole;
        return static_cast<T>(w / kFullSquared * both + w % kFullSquared * both / kFullSquared);
    }

    [[nodiscard]] constexpr Percent rest() const noexcept {
        return Percent{static_cast<std::uint8_t>(kFullWord - v)};
    }

    [[nodiscard]] constexpr float fraction() const noexcept {
        return static_cast<float>(v) / static_cast<float>(kFullWord);
    }

    [[nodiscard]] constexpr DecimalText text() const noexcept { return DecimalText{v}; }

    friend constexpr void json_field(JsonOut& o, JsonName key, Percent p) noexcept {
        o.field(key, p.v);
    }

    friend constexpr auto operator<=>(Percent, Percent) = default;

private:
    constexpr explicit Percent(std::uint8_t pct) noexcept : v(pct) {}

    std::uint8_t v = 0;
};

inline constexpr Percent Percent::kFull{kFullWord};

static_assert(std::is_trivially_copyable_v<Percent>);
static_assert(sizeof(Percent) == 1);
static_assert(Percent::clamped(101) == Percent::kFull && Percent::clamped(-1) == Percent{});

}
