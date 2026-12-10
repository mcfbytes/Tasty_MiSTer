// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <compare>
#include <cstdint>
#include <span>

#include "infra/affine.h"
#include "infra/seat.h"
#include "infra/span_cut.h"
#include "svc/input/autofire_rate_index.h"
#include "svc/types.h"

namespace mister::svc::input {

using ::mister::infra::affine::operator+=;

struct HeldFire {
    JoyMask bits{};
    AutofireRateIndex rate{};
    friend constexpr bool operator==(HeldFire, HeldFire) = default;
};

struct HeldFireCount {
    std::uint8_t v = 0;
    using affine_count = HeldFireCount;
    friend constexpr bool operator==(HeldFireCount, HeldFireCount) = default;
    friend constexpr auto operator<=>(HeldFireCount, HeldFireCount) = default;
};

class HeldFires {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr HeldFireCount kCapacity{AdvancedSlot::kCount};

    constexpr bool push(HeldFire f) noexcept {
        if (count_ >= kCapacity)
            return false;
        infra::affine::from(std::span<HeldFire>{fires_}, count_).front() = f;
        count_ += HeldFireCount{1};
        return true;
    }

    [[nodiscard]] constexpr std::span<const HeldFire> listed() const noexcept {
        return infra::affine::first(std::span<const HeldFire>{fires_}, count_);
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return count_ == HeldFireCount{}; }

    friend constexpr bool operator==(const HeldFires&, const HeldFires&) = default;

private:
    std::array<HeldFire, AdvancedSlot::kCount> fires_{};
    HeldFireCount count_{};
};

}
