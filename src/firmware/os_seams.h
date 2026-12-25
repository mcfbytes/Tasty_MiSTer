// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/load_refusal_sink.h"
#include "os/clock.h"
#include "os/delay.h"
#include "os/fbdev_probe.h"
#include "os/system_reset.h"

namespace mister::fw {

struct OsSeams {
    const os::IClock& clock;
    os::IDelay& delay;
    os::ISystemReset& reset;
    const os::IFbdevProbe& fbdev;
    hal::ILoadRefusalSink& refusals;
};

}
