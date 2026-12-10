// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "ui/launch_slot.h"
#include "ui/reader_request.h"

namespace mister::ui {

struct ReaderLaunch : LaunchSlot<ReaderRequest> {
    TASTY_SEAT_RESIDENT(Ui);
    using Request = ReaderRequest;
};

}
