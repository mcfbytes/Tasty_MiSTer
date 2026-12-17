// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>

namespace mister::hal {

enum class BoardId : std::uint8_t { De10Nano, De25Nano, Zynq7000, SpiSbc };
inline constexpr std::size_t kBoardCount = std::to_underlying(BoardId::SpiSbc) + 1;

}
