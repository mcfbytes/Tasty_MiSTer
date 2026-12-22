// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proto/types.h"

namespace mister::cores::minimig {

struct GuestResets {
    proto::ReplyWord bits{};

    [[nodiscard]] constexpr bool counted() const noexcept { return bits.nonzero(); }

    friend constexpr bool operator==(GuestResets, GuestResets) = default;
};

}
