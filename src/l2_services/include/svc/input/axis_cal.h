// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "proto/paddle_pos.h"
#include "svc/input/abs_value.h"

namespace mister::svc::input {

struct AxisCal {
    AbsValue min{};
    AbsValue max{};
    AbsValue flat{};
    AbsValue fuzz{};
    std::int32_t seen_max = 0;

    [[nodiscard]] constexpr bool spans() const noexcept { return max > min; }

    [[nodiscard]] constexpr std::int64_t width() const noexcept {
        return std::int64_t{max.v} - min.v + 1;
    }

    [[nodiscard]] constexpr std::int64_t centre() const noexcept { return min.v + width() / 2; }

    [[nodiscard]] constexpr bool hat() const noexcept {
        return (min == kSignedHatLow && max == kSignedHatHigh)
            || (min == AbsValue{} && max == kUnsignedHatHigh);
    }

    [[nodiscard]] constexpr std::int32_t pedal_at_top(AbsValue at) const noexcept {
        constexpr std::int64_t kFull = 127;
        return static_cast<std::int32_t>(
            kFull * (std::int64_t{at.v} - min.v) / (std::int64_t{max.v} - min.v) - kFull
        );
    }

    [[nodiscard]] constexpr std::int32_t pedal_at_bottom(AbsValue at) const noexcept {
        constexpr std::int32_t kLowByte = 128;
        return -pedal_at_top(at) - kLowByte;
    }

    [[nodiscard]] constexpr std::optional<proto::PaddlePos::Range> paddle_range() const noexcept {
        return proto::PaddlePos::Range::from(min.v).to(max.v);
    }

private:
    static constexpr AbsValue kSignedHatLow{-1};
    static constexpr AbsValue kSignedHatHigh{1};
    static constexpr AbsValue kUnsignedHatHigh{2};
};

constexpr bool AbsValue::below_centre_of(const AxisCal& cal, DpadThreshold edge) const noexcept {
    return v < cal.centre() - edge.of_range(cal.width());
}

constexpr bool AbsValue::above_centre_of(const AxisCal& cal, DpadThreshold edge) const noexcept {
    return v > cal.centre() + edge.of_range(cal.width());
}

constexpr std::int32_t AbsValue::recentred_in(
    const AxisCal& cal,
    std::int32_t reach
) const noexcept {
    constexpr std::int64_t kHalves = 2;
    const std::int64_t half = (std::int64_t{cal.max.v} - cal.min.v) / kHalves;
    if (half == 0)
        return 0;
    std::int32_t at = v;
    if (at < cal.min.v)
        at = cal.min.v;
    else if (at > cal.max.v)
        at = cal.max.v;
    const std::int64_t mid = (std::int64_t{cal.min.v} + cal.max.v) / kHalves;
    return static_cast<std::int32_t>((std::int64_t{at} - mid) * reach / half);
}

}
