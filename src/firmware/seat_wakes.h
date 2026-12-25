// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/xthread/wake_flag.h"

namespace mister::fw {

struct SeatWakes {
    TASTY_SEAT_EXEMPT(boot);

    xthread::WakeFlag io_wake;
    xthread::WakeFlag main_wake;
    xthread::WakeFlag ui_wake;
    xthread::WakeFlag input_wake;
    xthread::WakeFlag pcm_wake;
    xthread::WakeFlag nic_wake;
    xthread::WakeFlag launcher_wake;
    xthread::WakeFlag hd_wake;
    xthread::WakeFlag connect_wake;
    xthread::WakeFlag api_wake;
    xthread::WakeFlag capture_wake;
    xthread::WakeFlag encode_wake;
    xthread::WakeFlag rec_write_wake;
    xthread::WakeFlag diag_wake;
    xthread::WakeFlag prefetch_wake;

    xthread::WakeFlag disk_activity;
    xthread::WakeFlag edge_reset;
    xthread::WakeFlag hotplug;
    xthread::WakeFlag input_ctrl;
    xthread::WakeFlag main_stop;
    xthread::WakeFlag quiescing;
};

}
