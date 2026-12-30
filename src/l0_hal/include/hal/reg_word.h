// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "hal/reg_field.h"
#include "hal/link_halves.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/wrapping.h"
#include "os/screen_types.h"

namespace mister::hal {

struct RegWord {
    std::uint32_t v = 0;

    template <os::ScreenMeasure M>
    [[nodiscard]] static constexpr RegWord of(M measure) noexcept {
        return RegWord{measure.v};
    }

    [[nodiscard]] static constexpr RegWord of(LinkHalves h) noexcept {
        return h.joined([](std::uint32_t w) { return RegWord{w}; });
    }

    [[nodiscard]] constexpr std::uint32_t bits() const noexcept { return v; }

    [[nodiscard]] constexpr bool intersects(RegWord mask) const noexcept {
        return (v & mask.v) != 0u;
    }

    [[nodiscard]] constexpr bool any() const noexcept { return v != 0u; }

    [[nodiscard]] constexpr RegWord masked(RegWord mask) const noexcept {
        return RegWord{v & mask.v};
    }

    template <class Decode>
    [[nodiscard]] constexpr decltype(auto) decoded(Decode&& decode) const noexcept {
        return decode(v);
    }

    template <class Store>
    void emit(Store&& store) const noexcept {
        store(v);
    }

    void store_to(volatile std::uint32_t* at) const noexcept { *at = v; }

    [[nodiscard]] constexpr TickSpan ticks_since(RegWord earlier) const noexcept {
        return TickSpan{infra::wrapping_sub(v, earlier.v)};
    }

    [[nodiscard]] constexpr LinkHalves halves() const noexcept { return LinkHalves::of(v); }

    [[nodiscard]] constexpr Error refusal(Errc why, infra::ErrorSite at) const noexcept {
        return Error{why, at, v};
    }

    friend constexpr bool operator==(RegWord, RegWord) = default;
};

template <std::unsigned_integral Rep>
constexpr auto RegField<Rep>::get(RegWord word) const noexcept -> Value
    requires std::same_as<Rep, std::uint32_t>
{
    return Value{get(word.v)};
}

constexpr LwOffset LwOffset::of(RegWord w) noexcept {
    return LwOffset{w.v};
}

constexpr LwExtent LwExtent::of(RegWord w) noexcept {
    return LwExtent{w.v};
}

constexpr FabricAddr FabricAddr::of(RegWord w) noexcept {
    return FabricAddr{w.v};
}

constexpr FabricBytes FabricBytes::of(RegWord w) noexcept {
    return FabricBytes{w.v};
}

}
