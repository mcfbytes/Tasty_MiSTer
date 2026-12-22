// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>

#include "infra/byte_count.h"
#include "os/types.h"

namespace mister::proto {

struct StageDest {

    static constexpr os::FileSize kSpace{std::uint64_t{1} << 24};
    static constexpr infra::ByteCount kCopyUnit{2};
    std::uint32_t v = 0;

    [[nodiscard]] constexpr bool lands(os::FileSize len) const noexcept {
        const os::FileSize at{v};
        return !at.misaligned_to(kCopyUnit)
            && !len.misaligned_to(kCopyUnit)
            && at < kSpace
            && len <= kSpace - at;
    }

    [[nodiscard]] constexpr StageDest advanced(os::FileSize by) const noexcept {
        return StageDest{v + by.low_word()};
    }

    friend constexpr bool operator==(StageDest, StageDest) = default;
    friend constexpr auto operator<=>(StageDest, StageDest) = default;
};

}
