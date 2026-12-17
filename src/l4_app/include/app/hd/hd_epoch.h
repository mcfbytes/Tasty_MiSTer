// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/hd/hd_flip_seq.h"
#include "infra/serial.h"

namespace mister::app::hd {

struct HdEpoch {
    std::uint32_t v = 0;
    using serial_rule = infra::serial::SkipZero<std::uint32_t>;

    [[nodiscard]] constexpr HdEpoch next() const noexcept { return infra::serial::next(*this); }

    constexpr bool operator==(const HdEpoch&) const noexcept = default;
};

}
