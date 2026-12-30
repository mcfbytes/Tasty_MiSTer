// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>
#include <limits>

#include "cores/mac/sonic_word.h"
#include "infra/byte_count.h"
#include "svc/nic_card_setup.h"

namespace mister::cores::mac {

struct GuestAddress {
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr GuestAddress of(
        SonicWord high,
        SonicWord low,
        svc::GuestAddressBits bits
    ) noexcept {
        const std::uint32_t full = (std::uint32_t{high.v}
                                    << std::numeric_limits<std::uint16_t>::digits)
            | low.v;
        return GuestAddress{bits == svc::GuestAddressBits::Bits32 ? full : full & kBits24};
    }

    [[nodiscard]] constexpr infra::ByteCount odd_lead() const noexcept {
        return infra::ByteCount{v & 1u};
    }

    [[nodiscard]] constexpr infra::ByteCount longword_lead() const noexcept {
        return infra::ByteCount{v & 3u};
    }

    [[nodiscard]] constexpr infra::ByteCount below(GuestAddress top) const noexcept {
        return infra::ByteCount{top.v - v};
    }

    [[nodiscard]] constexpr GuestAddress even() const noexcept { return GuestAddress{v & ~1u}; }

    [[nodiscard]] constexpr GuestAddress advanced(infra::ByteCount n) const noexcept {
        return GuestAddress{static_cast<std::uint32_t>(v + n.v)};
    }

    [[nodiscard]] constexpr bool past_24_bits() const noexcept { return v > kBits24; }

    [[nodiscard]] constexpr GuestAddress low_24() const noexcept {
        return GuestAddress{v & kBits24};
    }

    friend constexpr bool operator==(GuestAddress, GuestAddress) = default;
    friend constexpr auto operator<=>(GuestAddress, GuestAddress) = default;

private:
    static constexpr std::uint32_t kBits24 = 0x00FF'FFFF;
};

}
