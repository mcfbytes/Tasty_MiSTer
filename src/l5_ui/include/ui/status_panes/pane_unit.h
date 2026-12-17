// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "infra/decimal_text.h"

namespace mister::ui {

struct PaneUnit {
    std::size_t v = 0;

    [[nodiscard]] infra::DecimalText number() const noexcept { return infra::DecimalText{v + 1}; }

    [[nodiscard]] constexpr bool below(std::size_t n) const noexcept { return v < n; }

    friend constexpr bool operator==(PaneUnit, PaneUnit) = default;
};

}
