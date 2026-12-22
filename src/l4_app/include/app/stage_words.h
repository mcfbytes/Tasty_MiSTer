// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/lw_word.h"
#include "infra/seat_owner_main.h"

namespace mister::app {

struct StageWords {
    LwWord<infra::seat_owner::Main> doorbell;
    LwWord<infra::seat_owner::Main> done;
    LwWord<infra::seat_owner::Main> base;
    LwWord<infra::seat_owner::Main> size;
};

}
