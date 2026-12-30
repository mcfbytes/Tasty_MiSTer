// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/decimal_text.h"
#include "infra/json_out.h"
#include "infra/saturating.h"
#include "infra/seat.h"
#include "infra/wrapping.h"

namespace mister::infra {

struct Tally {
    TASTY_SEAT_EXEMPT(component);
    std::uint32_t v = 0;

    template <class Held>
        requires requires(const Held& h) { h.size(); }
    [[nodiscard]] static constexpr Tally size_of(const Held& held) noexcept {
        return Tally{static_cast<std::uint32_t>(held.size())};
    }

    constexpr void add(Tally by = Tally{1}) noexcept { v = wrapping_add(v, by.v); }

    constexpr void set(Tally n) noexcept { v = n.v; }

    [[nodiscard]] constexpr Tally sum(Tally by) const noexcept {
        return Tally{wrapping_add(v, by.v)};
    }

    [[nodiscard]] constexpr Tally since(Tally earlier) const noexcept {
        return Tally{wrapping_sub(v, earlier.v)};
    }

    [[nodiscard]] constexpr Tally pinned_sum(Tally by) const noexcept {
        return Tally{infra::sat_add(v, by.v)};
    }

    [[nodiscard]] constexpr bool reached(Tally bound) const noexcept { return bound.v <= v; }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr void json_field(infra::JsonOut& o, infra::JsonName key, Tally t) noexcept {
        o.field(key, t.v);
    }

    friend constexpr bool operator==(Tally, Tally) = default;
};

}
