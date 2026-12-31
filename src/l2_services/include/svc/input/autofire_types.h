// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace mister::svc::input {

struct HeldFrames;

struct AutofirePattern {
    std::uint64_t v = 0;
    [[nodiscard]] constexpr bool presses(HeldFrames phase) const noexcept;
    friend constexpr bool operator==(AutofirePattern, AutofirePattern) = default;
};

static_assert(
    std::is_same_v<decltype(AutofirePattern::v), std::uint64_t>,
    "the frame bounds below and in autofire_rules.h count a uint64_t's bits"
);

struct HeldFrames {
    std::uint64_t v = 0;
    using affine_count = HeldFrames;

    [[nodiscard]] constexpr HeldFrames phase_in(HeldFrames cycle) const noexcept {
        return cycle.v == 0 ? HeldFrames{} : HeldFrames{v % cycle.v};
    }

    [[nodiscard]] constexpr AutofirePattern only_frame() const noexcept {
        constexpr std::uint64_t kPatternFrames = std::numeric_limits<std::uint64_t>::digits;
        return AutofirePattern{v < kPatternFrames ? std::uint64_t{1} << v : std::uint64_t{}};
    }

    friend constexpr bool operator==(HeldFrames, HeldFrames) = default;
    friend constexpr auto operator<=>(HeldFrames, HeldFrames) = default;
};

constexpr bool AutofirePattern::presses(HeldFrames phase) const noexcept {
    return (v & phase.only_frame().v) != 0u;
}

struct AutofireFrame {
    std::uint64_t v = 0;
    using affine_count = HeldFrames;
    friend constexpr bool operator==(AutofireFrame, AutofireFrame) = default;
    friend constexpr auto operator<=>(AutofireFrame, AutofireFrame) = default;
};

struct AutofireRateCount {
    std::uint8_t v = 0;
    using affine_count = AutofireRateCount;
    friend constexpr bool operator==(AutofireRateCount, AutofireRateCount) = default;
    friend constexpr auto operator<=>(AutofireRateCount, AutofireRateCount) = default;
};

}
