// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace mister::cores {

struct ConfigSlotRules {
    std::string_view empty_text{};
    bool startup_needs_file = false;
    bool save_returns = false;
};

}
