// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/decimal_text.h"
#include "infra/prelude.h"

namespace mister::os {

struct SignalNumber {
    int v = 0;

    struct StatusBase {
        int v = 0;
        friend constexpr bool operator==(StatusBase, StatusBase) = default;
    };

    [[nodiscard]] constexpr int shell_status(StatusBase base) const noexcept { return base.v + v; }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(SignalNumber, SignalNumber) = default;
};

}
