// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::proto::link {

enum class KeyStoreCodes : std::uint8_t { Ps2 = 0, NativeKeycode = 1, Unrecognised = 2 };

}
