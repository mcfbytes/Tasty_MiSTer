// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "os/card_name.h"
#include "os/host_types.h"

namespace mister::os {

struct CardFacts {
    TASTY_SEAT_EXEMPT(component);
    ByteSize size{};
    CardName name{};
    CardMaker maker{};
};

}
