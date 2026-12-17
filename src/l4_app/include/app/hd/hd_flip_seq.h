// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/serial.h"

namespace mister::app::hd {

struct FlipSeq {
    std::uint32_t v = 0;
    using serial_rule = infra::serial::ThroughZero<std::uint32_t>;

    [[nodiscard]] constexpr FlipSeq next() const noexcept { return infra::serial::next(*this); }

    constexpr bool operator==(const FlipSeq&) const noexcept = default;
};

}
