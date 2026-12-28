// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/crc32.h"
#include "infra/seat.h"
#include "svc/types.h"

namespace mister::cores::n64 {

inline constexpr std::size_t kBootcodeBegin = 0x40;
inline constexpr std::size_t kBootcodeAleckEnd = 0xc00;
inline constexpr std::size_t kBootcodeEnd = 0x1000;

class BootcodeSum final {
    TASTY_SEAT_RESIDENT(Main);

public:
    [[nodiscard]] constexpr std::array<svc::Crc32, 2> sums(
        std::span<const std::uint8_t> chunk
    ) const noexcept {
        if (chunk.size() < kBootcodeEnd)
            return {};
        const std::uint32_t aleck = infra::crc32_of(
            chunk.subspan(kBootcodeBegin, kBootcodeAleckEnd - kBootcodeBegin)
        );
        const std::uint32_t full = infra::crc32_update(
            aleck,
            chunk.subspan(kBootcodeAleckEnd, kBootcodeEnd - kBootcodeAleckEnd)
        );
        return {svc::Crc32{full}, svc::Crc32{aleck}};
    }
};

}
