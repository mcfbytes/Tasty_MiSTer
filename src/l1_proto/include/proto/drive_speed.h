// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "proto/types.h"

namespace mister::proto {

enum class DriveSpeed : std::uint8_t { Original, Double, Quad, Max };

struct RateMultiple {
    std::uint8_t v = 1;

    static const RateMultiple kOwn;
    static const RateMultiple kDouble;
    static const RateMultiple kQuad;

    [[nodiscard]] static constexpr std::optional<RateMultiple> of(DriveSpeed speed) noexcept {
        switch (speed) {
            case DriveSpeed::Original:
                return kOwn;
            case DriveSpeed::Double:
                return kDouble;
            case DriveSpeed::Quad:
                return kQuad;
            case DriveSpeed::Max:
                break;
        }
        return std::nullopt;
    }

    [[nodiscard]] constexpr BlockCount blocks(BlockCount own) const noexcept {
        return own * std::uint32_t{v};
    }

    [[nodiscard]] constexpr std::chrono::milliseconds time(
        std::chrono::milliseconds own
    ) const noexcept {
        return own / v;
    }

    friend constexpr bool operator==(RateMultiple, RateMultiple) = default;
};

inline constexpr RateMultiple RateMultiple::kOwn{1};
inline constexpr RateMultiple RateMultiple::kDouble{2};
inline constexpr RateMultiple RateMultiple::kQuad{4};

}
