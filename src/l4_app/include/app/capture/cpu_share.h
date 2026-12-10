// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <compare>
#include <concepts>
#include <cstdint>

#include "infra/decimal_text.h"
#include "infra/json_out.h"
#include "infra/percent.h"

namespace mister::app::capture {

struct CpuShare {
    constexpr CpuShare() noexcept = default;

    template <std::integral I>
    [[nodiscard]] static constexpr CpuShare measured(I pct) noexcept {
        if (pct <= 0)
            return CpuShare{};
        const auto n = static_cast<std::uint64_t>(pct);
        return CpuShare{static_cast<std::uint8_t>(n < kMaxWord ? n : kMaxWord)};
    }

    [[nodiscard]] static constexpr CpuShare of(infra::Percent::Spans spans) noexcept {
        if (spans.part <= spans.part.zero() || spans.whole <= spans.whole.zero())
            return CpuShare{};
        return measured(spans.part.count() * kFullWord / spans.whole.count());
    }

    [[nodiscard]] static constexpr CpuShare of(infra::Percent limit) noexcept {
        return CpuShare{limit.part_of(kFullWord)};
    }

    [[nodiscard]] constexpr infra::DecimalText text() const noexcept {
        return infra::DecimalText{v};
    }

    friend constexpr void json_field(infra::JsonOut& o, infra::JsonName key, CpuShare s) noexcept {
        o.field(key, s.v);
    }

    friend constexpr bool operator==(CpuShare, CpuShare) = default;
    friend constexpr auto operator<=>(CpuShare, CpuShare) = default;

    friend constexpr bool operator==(CpuShare a, infra::Percent b) noexcept { return a == of(b); }

    friend constexpr auto operator<=>(CpuShare a, infra::Percent b) noexcept { return a <=> of(b); }

private:
    static constexpr std::uint8_t kFullWord = 100;
    static constexpr std::uint64_t kMaxWord = 0xFF;

    constexpr explicit CpuShare(std::uint8_t pct) noexcept : v(pct) {}

    std::uint8_t v = 0;
};

}
