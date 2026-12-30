// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>

#include "infra/affine.h"
#include "infra/json_name.h"
#include "infra/json_out.h"
#include "infra/narrow_duration.h"
#include "infra/wrapping.h"
#include "os/clock.h"

namespace mister::reactor {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;
using ::mister::infra::affine::operator*;
using ::mister::infra::affine::operator+=;
using ::mister::infra::affine::operator-=;

using MonoInstant = os::MonoInstant;

using RoundSpan = infra::Nanos32;

[[nodiscard]] constexpr RoundSpan round_span(std::chrono::nanoseconds d) noexcept {
    return infra::saturated<RoundSpan>(d);
}

struct FrameSeq {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr FrameSeq next() const noexcept {
        return FrameSeq{infra::wrapping_add(v, 1u)};
    }

    [[nodiscard]] constexpr std::uint32_t word() const noexcept {
        const std::uint32_t w = v;
        return w;
    }

    friend constexpr bool operator==(FrameSeq, FrameSeq) = default;
    friend constexpr auto operator<=>(FrameSeq, FrameSeq) = default;
};

struct LeadUpSlot {
    std::uint32_t v = 0;
    friend constexpr bool operator==(LeadUpSlot, LeadUpSlot) = default;
};

struct RoundSeq {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr RoundSeq next() const noexcept {
        return RoundSeq{infra::wrapping_add(v, 1u)};
    }

    template <std::uint32_t N>
    [[nodiscard]] constexpr LeadUpSlot lead_slot() const noexcept {
        static_assert(N != 0 && (N & (N - 1u)) == 0, "a power-of-two ring");
        return LeadUpSlot{v & (N - 1u)};
    }

    friend constexpr void json_field(infra::JsonOut& o, infra::JsonName key, RoundSeq s) noexcept {
        o.field(key, s.v);
    }

    friend constexpr bool operator==(RoundSeq, RoundSeq) = default;
};

}
