// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "infra/decimal_text.h"

namespace mister::app::hd {

struct StepNumber {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr StepNumber clamped(std::size_t n) noexcept {
        constexpr std::size_t kTop = std::numeric_limits<std::uint8_t>::max();
        return StepNumber{static_cast<std::uint8_t>(std::min(n, kTop))};
    }

    [[nodiscard]] constexpr infra::DecimalText text() const noexcept {
        return infra::DecimalText{v};
    }

    friend constexpr bool operator==(StepNumber, StepNumber) = default;
};

}
