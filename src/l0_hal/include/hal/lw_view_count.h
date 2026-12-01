// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/decimal_text.h"
#include "infra/seat.h"

namespace mister::hal {

class LwViewHold;

class LwViewCount {
    TASTY_SEAT_RESIDENT(Main);

public:
    [[nodiscard]] bool none() const noexcept { return out_ == 0; }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{out_}; }

private:
    friend class LwViewHold;
    unsigned out_ = 0;
};

}
