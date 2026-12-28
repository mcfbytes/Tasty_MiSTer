// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <limits>

#include "infra/percent.h"
#include "infra/seat.h"

namespace mister::os {

class FfStrength {
    TASTY_SEAT_EXEMPT(component);

public:
    static const FfStrength kFull;

    constexpr FfStrength() noexcept = default;

    [[nodiscard]] static constexpr FfStrength of_signed(std::int16_t level) noexcept {
        return FfStrength{level};
    }

    [[nodiscard]] static constexpr FfStrength of_byte(std::uint8_t byte) noexcept {
        return FfStrength{static_cast<std::int16_t>(
            std::int32_t{byte}
            * std::numeric_limits<std::int16_t>::max()
            / std::numeric_limits<std::uint8_t>::max()
        )};
    }

    [[nodiscard]] constexpr FfStrength scaled(infra::Percent share) const noexcept {
        return FfStrength{share.part_of(v)};
    }

    [[nodiscard]] constexpr bool none() const noexcept { return v == 0; }

    [[nodiscard]] constexpr std::int16_t to_kernel() const noexcept { return v; }

    friend constexpr bool operator==(FfStrength, FfStrength) = default;

private:
    constexpr explicit FfStrength(std::int16_t level) noexcept : v(level) {}

    std::int16_t v = 0;
};

inline constexpr FfStrength FfStrength::kFull{std::numeric_limits<std::int16_t>::max()};

static_assert(sizeof(FfStrength) == 2);
static_assert(FfStrength::of_byte(0xFF) == FfStrength::kFull);

}
