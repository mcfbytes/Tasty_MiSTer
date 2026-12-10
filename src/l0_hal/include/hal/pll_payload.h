// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <concepts>
#include <cstdint>

#include "hal/link_halves.h"

namespace mister::hal {

inline constexpr std::uint32_t kPllAsymmetricBit = 0x20000;
inline constexpr unsigned kPllDivHalfShift = 8;

inline constexpr std::uint32_t kPllZeroFraction = 1;

struct PllPayload {
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr PllPayload counter(std::uint32_t div) noexcept {
        if (div & 1u) {
            return PllPayload{
                kPllAsymmetricBit | (((div / 2u) + 1u) << kPllDivHalfShift) | (div / 2u)
            };
        }
        return PllPayload{((div / 2u) << kPllDivHalfShift) | (div / 2u)};
    }

    [[nodiscard]] static constexpr PllPayload divide_by(std::uint32_t div) noexcept;

    [[nodiscard]] constexpr LinkHalves halves() const noexcept { return LinkHalves::of(v); }

    template <std::integral Word>
    constexpr void store_into(Word& slot) const noexcept {
        slot = static_cast<Word>(v);
    }

    friend constexpr bool operator==(PllPayload, PllPayload) = default;
};

inline constexpr PllPayload kPllBypassPayload{0x10000};
inline constexpr PllPayload kPllNPayload = kPllBypassPayload;
inline constexpr PllPayload kPllChargePumpValue{2};
inline constexpr PllPayload kPllBandwidthValue{7};

constexpr PllPayload PllPayload::divide_by(std::uint32_t div) noexcept {
    return div == 1u ? kPllBypassPayload : counter(div);
}

}
