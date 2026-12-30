// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/replay_status.h"

namespace mister::app {

class ICmdVerbSink;
class ScreenshotPump;

struct UiBootLends {
    ICmdVerbSink& route;
    ScreenshotPump& shots;
    const ReplayStatusCell& replay;
};

}
