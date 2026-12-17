// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

namespace mister::svc::input {

inline constexpr std::uint32_t kFnvOffsetBasis = 0x811c9dc5u;
inline constexpr std::uint32_t kFnvPrime = 0x01000193u;

[[nodiscard]] constexpr std::uint32_t fnv1a_32(
    std::string_view bytes,
    std::uint32_t seed = kFnvOffsetBasis
) noexcept {
    std::uint32_t h = seed;
    for (const char c : bytes) {
        h ^= static_cast<std::uint8_t>(c);
        h *= kFnvPrime;
    }
    return h;
}

}
