// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"

namespace mister::fw {

class ModeWires {
    TASTY_SEAT_EXEMPT(boot);

public:
    ModeWires() = default;
    ModeWires(const ModeWires&) = delete;
    ModeWires& operator=(const ModeWires&) = delete;
    virtual ~ModeWires() = default;
};

}
