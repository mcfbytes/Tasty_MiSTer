// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <limits>
#include <ratio>

#include "cores/mac/sonic_word.h"
#include "infra/byte_count.h"

namespace mister::cores::mac {

struct SonicPair {

    using WatchdogTime = std::chrono::duration<std::uint64_t, std::ratio<1, 10'000'000>>;

    SonicWord low{};
    SonicWord high{};

    [[nodiscard]] constexpr bool zero() const noexcept { return low.zero() && high.zero(); }

    [[nodiscard]] constexpr bool below(SonicWord limit) const noexcept {
        return value_() < limit.v;
    }

    [[nodiscard]] constexpr SonicPair after(WatchdogTime passed) const noexcept {
        const std::uint32_t left = value_();
        if (passed.count() >= left)
            return {};
        return of_(static_cast<std::uint32_t>(left - passed.count()));
    }

    [[nodiscard]] constexpr SonicPair advanced(infra::ByteCount n) const noexcept {
        return of_(value_() + static_cast<std::uint32_t>(n.v));
    }

    [[nodiscard]] constexpr SonicPair less_words_of(infra::ByteCount n) const noexcept {
        return of_(value_() - static_cast<std::uint32_t>((n.v + 1u) / 2u));
    }

    friend constexpr bool operator==(SonicPair, SonicPair) = default;

private:
    static constexpr int kWordBits = std::numeric_limits<std::uint16_t>::digits;

    [[nodiscard]] static constexpr SonicPair of_(std::uint32_t x) noexcept {
        return SonicPair{
            .low = SonicWord{static_cast<std::uint16_t>(x)},
            .high = SonicWord{static_cast<std::uint16_t>(x >> kWordBits)}
        };
    }

    [[nodiscard]] constexpr std::uint32_t value_() const noexcept {
        return (std::uint32_t{high.v} << kWordBits) | low.v;
    }
};

static_assert(
    SonicPair{.low = {0xFFFF}, .high = {0x1234}}.advanced(infra::ByteCount{1})
    == SonicPair{.low = {0}, .high = {0x1235}}
);
static_assert(
    SonicPair{}.less_words_of(infra::ByteCount{1}) == SonicPair{.low = {0xFFFF}, .high = {0xFFFF}}
);

}
