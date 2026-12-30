// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/serial.h"

namespace mister::proto {

struct RunGen {
    std::uint32_t v = 0;
    using serial_rule = infra::serial::SkipZero<std::uint32_t>;

    [[nodiscard]] constexpr RunGen next() const noexcept { return infra::serial::next(*this); }

    friend constexpr bool operator==(RunGen, RunGen) = default;
};

static_assert(RunGen{0xFFFFFFFFu}.next() == RunGen{1});

}
