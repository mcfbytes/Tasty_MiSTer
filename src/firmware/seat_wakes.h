// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/wake_flag.h"

namespace mister::fw {

struct SeatWakes {
    TASTY_SEAT_EXEMPT(boot);

    xthread::ParkWake<SeatTag::Io> io_wake;
    xthread::ParkWake<SeatTag::Main> main_wake;
    xthread::ParkWake<SeatTag::Ui> ui_wake;
    xthread::ParkWake<SeatTag::Input> input_wake;
    xthread::ParkWake<SeatTag::Pcm> pcm_wake;
    xthread::ParkWake<SeatTag::Nic> nic_wake;
    xthread::ParkWake<SeatTag::Launcher> launcher_wake;
    xthread::ParkWake<SeatTag::HdOsd> hd_wake;
    xthread::ParkWake<SeatTag::Connect> connect_wake;
    xthread::ParkWake<SeatTag::Api> api_wake;
    xthread::ParkWake<SeatTag::Capture> capture_wake;
    xthread::ParkWake<SeatTag::Encode> encode_wake;
    xthread::ParkWake<SeatTag::RecWrite> rec_write_wake;
    xthread::ParkWake<SeatTag::Diag> diag_wake;
    xthread::ParkWake<SeatTag::Prefetch> prefetch_wake;

    xthread::WakeFlag disk_activity;
    xthread::WakeFlag edge_reset;
    xthread::WakeFlag hotplug;
    xthread::WakeFlag input_ctrl;
    xthread::WakeFlag main_stop;
    xthread::WakeFlag quiescing;
};

}
