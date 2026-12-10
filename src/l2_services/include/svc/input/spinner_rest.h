// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::svc::input {

struct SpinnerRest {
    std::int32_t v = 0;
    friend constexpr bool operator==(SpinnerRest, SpinnerRest) = default;
};

inline constexpr SpinnerRest kRestPerCount{100};

}
