// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/endian.h"

namespace mister::svc::video {

struct Nits {
    std::uint16_t v = 0;
    static const Nits kMin;
    static const Nits kMax;

    [[nodiscard]] static constexpr std::optional<Nits> of(std::uint32_t n) noexcept {
        if (n < kMin.v || n > kMax.v)
            return std::nullopt;
        return Nits{static_cast<std::uint16_t>(n)};
    }

    [[nodiscard]] std::array<std::uint8_t, sizeof(std::uint16_t)> le_bytes() const noexcept {
        std::array<std::uint8_t, sizeof(std::uint16_t)> out{};
        infra::store_le<std::uint16_t>(std::span{out}, v);
        return out;
    }

    friend constexpr bool operator==(Nits, Nits) = default;
};

inline constexpr Nits Nits::kMin{100};
inline constexpr Nits Nits::kMax{10000};

struct HdrLevels {
    static constexpr Nits kDefaultMax{1000};
    static constexpr Nits kDefaultAverage{250};
    Nits max = kDefaultMax;
    Nits average = kDefaultAverage;
    friend constexpr bool operator==(HdrLevels, HdrLevels) = default;
};

}
