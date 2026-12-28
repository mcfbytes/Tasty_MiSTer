// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/decimal_text.h"
#include "infra/endian.h"
#include "proto/spinner_travel.h"

namespace mister::svc::input {

struct AxisCal;

struct DpadThreshold {
    std::uint8_t percent = 50;

    [[nodiscard]] static constexpr DpadThreshold of_key(std::uint8_t key) noexcept {
        return DpadThreshold{key};
    }

    [[nodiscard]] constexpr std::int64_t of_range(std::int64_t range) const noexcept {
        constexpr std::int64_t kPercentOfTwoHalves = 200;
        return range * percent / kPercentOfTwoHalves;
    }

    friend constexpr bool operator==(DpadThreshold, DpadThreshold) = default;
};

struct AbsValue {
    std::int32_t v = 0;

    [[nodiscard]] static constexpr AbsValue load_le(
        std::span<const std::byte, sizeof(std::int32_t)> word
    ) noexcept {
        return AbsValue{infra::load_le<std::int32_t>(word)};
    }

    constexpr void store_le(std::span<std::byte, sizeof(std::int32_t)> word) const noexcept {
        infra::store_le<std::int32_t>(word, v);
    }

    [[nodiscard]] constexpr AbsValue mirrored_in(AbsValue extent) const noexcept {
        return AbsValue{extent.v - v};
    }

    [[nodiscard]] constexpr proto::SpinnerTravel travel_from(AbsValue earlier) const noexcept {
        return proto::SpinnerTravel{v - earlier.v};
    }

    [[nodiscard]] constexpr bool below_centre_of(
        const AxisCal& cal,
        DpadThreshold edge
    ) const noexcept;
    [[nodiscard]] constexpr bool above_centre_of(
        const AxisCal& cal,
        DpadThreshold edge
    ) const noexcept;

    [[nodiscard]] constexpr std::int32_t recentred_in(
        const AxisCal& cal,
        std::int32_t reach
    ) const noexcept;

    [[nodiscard]] constexpr infra::DecimalText reading() const noexcept {
        constexpr std::size_t kDigits = 4;
        return infra::DecimalText::zero_padded(v, kDigits);
    }

    friend constexpr auto operator<=>(AbsValue, AbsValue) = default;
};

}
