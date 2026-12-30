// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::ui {

struct HdPlanState {
    enum class Gate : std::uint8_t { None };

    [[nodiscard]] bool open(Gate) const { return true; }
};

}
