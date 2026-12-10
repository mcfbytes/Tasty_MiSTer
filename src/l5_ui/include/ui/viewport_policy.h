// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::ui {

struct ViewportPolicy {
    bool lookahead = true;
    bool browse_expand = false;
    friend constexpr bool operator==(ViewportPolicy, ViewportPolicy) = default;
};

}
