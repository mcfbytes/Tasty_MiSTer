// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::cores {

enum class ScsiStatus : std::uint8_t { Good = 0x00, Check = 0x02 };
static_assert(sizeof(ScsiStatus) == 1, "one byte on every wire that carries it");

}
