// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/screenshot_queue.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::fw {

struct CaptureWires {
    TASTY_SEAT_EXEMPT(boot);

    app::ScreenshotQueue shots_;
};

}
