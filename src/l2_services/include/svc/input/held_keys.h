// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

#include "svc/types.h"

namespace mister::svc::input {

inline constexpr std::size_t kDownWords = 14;
using HeldKeys = KeyDownSet<kDownWords>;

inline constexpr HeldKeys kKeyboardKeys = [] {
    HeldKeys s{};
    for (std::uint16_t c = 0; c < EvdevCode::kVirtualBase; ++c)
        s = s.with(EvdevCode{c});
    return s;
}();

}
