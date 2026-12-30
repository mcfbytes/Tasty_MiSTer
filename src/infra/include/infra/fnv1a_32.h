// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "infra/wrapping.h"

namespace mister::infra {

inline constexpr std::uint32_t kFnvOffsetBasis = 0x811c9dc5u;
inline constexpr std::uint32_t kFnvPrime = 0x01000193u;

[[nodiscard]] constexpr std::uint32_t fnv1a_32_step(std::uint32_t h, std::uint8_t b) noexcept {
    return wrapping_mul(h ^ std::uint32_t{b}, kFnvPrime);
}

[[nodiscard]] constexpr std::uint32_t fnv1a_32(
    std::string_view bytes,
    std::uint32_t seed = kFnvOffsetBasis
) noexcept {
    std::uint32_t h = seed;
    for (const char c : bytes)
        h = fnv1a_32_step(h, static_cast<std::uint8_t>(c));
    return h;
}

static_assert(fnv1a_32("") == 0x811c9dc5u);
static_assert(fnv1a_32("a") == 0xe40c292cu);
static_assert(fnv1a_32("foobar") == 0xbf9cf968u);
static_assert(fnv1a_32("bar", fnv1a_32("foo")) == 0xbf9cf968u);

}
