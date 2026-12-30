// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

#include "cores/mac/cd_sample.h"

namespace mister::cores::mac {

struct MacCdGain {
    std::int32_t v = 0;

    [[nodiscard]] static constexpr MacCdGain of(std::byte volume) noexcept {
        const auto fifth = [](std::uint64_t x) {
            return x * x * x * x * x;
        };
        constexpr std::uint64_t kFull = 0xFF;
        const std::uint64_t scale = fifth(kFull);
        const std::uint64_t level = fifth(std::to_integer<std::uint64_t>(volume));
        return MacCdGain{
            static_cast<std::int32_t>(((level << (kFractionBits + 1)) + scale) / (2 * scale))
        };
    }

    [[nodiscard]] constexpr CdSample scaled(CdSample in) const noexcept {
        return CdSample{static_cast<std::int16_t>((in.v * v) >> kFractionBits)};
    }

    friend constexpr bool operator==(MacCdGain, MacCdGain) = default;

private:
    static constexpr unsigned kFractionBits = 15;
};

static_assert(MacCdGain::of(std::byte{0xFF}) == MacCdGain{32768});

}
