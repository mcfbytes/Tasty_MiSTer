// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::proto::link {

enum class BlockPollRoute : std::uint8_t { Spi, UntilIdle, Never };

}
