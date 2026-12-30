// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/serial.h"

namespace mister::proto {

struct DoorGen {
    std::uint32_t v = 0;
    using serial_rule = infra::serial::SkipZero<std::uint32_t>;

    [[nodiscard]] constexpr DoorGen next() const noexcept { return infra::serial::next(*this); }

    friend constexpr bool operator==(DoorGen, DoorGen) = default;
};

static_assert(DoorGen{0xFFFFFFFFu}.next() == DoorGen{1});

}
