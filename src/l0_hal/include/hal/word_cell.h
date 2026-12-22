// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

#include "hal/reg_access.h"

namespace mister::hal {

struct WordCell {
    enum class Reg : std::uint32_t { Value = 0x00 };
    static constexpr std::size_t kSize = 4;
    static constexpr RegAccess kAccess = RegAccess::ReadWrite;
};

}
