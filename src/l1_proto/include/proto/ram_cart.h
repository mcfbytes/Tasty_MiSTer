// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

namespace mister::proto {

enum class RamCart : std::uint8_t { None = 0, Dram1M = 2, Dram4M = 3 };

[[nodiscard]] constexpr std::byte wire_byte(RamCart cart) noexcept {
    return std::byte{static_cast<std::uint8_t>(cart)};
}

}
