// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/endian.h"

namespace mister::cores::mac {

struct CdSample {
    std::int16_t v = 0;
    static constexpr std::size_t kBytes = sizeof(std::int16_t);

    [[nodiscard]] static constexpr CdSample of_le(std::span<const std::byte, kBytes> b) noexcept {
        return CdSample{infra::load_le<std::int16_t>(b)};
    }

    constexpr void store_le(std::span<std::byte, kBytes> out) const noexcept {
        infra::store_le<std::int16_t>(out, v);
    }

    friend constexpr bool operator==(CdSample, CdSample) = default;
};

}
