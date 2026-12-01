// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

#include "hal/reg_access.h"
#include "hal/reg_word.h"

namespace mister::boards::agilex5 {

struct PairStatBlock {
    enum class Reg : std::uint32_t { PairStat = 0 };
    static constexpr std::size_t kSize = sizeof(std::uint32_t);
    static constexpr hal::RegAccess kAccess = hal::RegAccess::ReadOnly;

    static constexpr hal::RegWord kOvf{1u};

    [[nodiscard]] static constexpr bool overflowed(hal::RegWord w) noexcept {
        return w.intersects(kOvf);
    }
};

}
