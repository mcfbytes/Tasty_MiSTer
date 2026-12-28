// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::cores {

enum class CartHeader : std::uint8_t { None, Ines, MegaDrive, Snes };

enum class CartSave : std::uint8_t {
    Unsaid,
    Battery,
    WorkRam,
};

}
