// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "boot_parts.h"
#include "capture_wires.h"
#include "device_wires.h"
#include "disc_wires.h"
#include "ground.h"
#include "input_wires.h"
#include "mode_wires.h"
#include "nic_wires.h"
#include "pcm_wires.h"
#include "recorder_wires.h"
#include "replay_wires.h"
#include "surface_wires.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/pause_latches.h"
#include "seat_outcomes.h"
#include "seat_wakes.h"
#include "zone_watch.h"

namespace mister::fw {

struct Wires {
    TASTY_SEAT_EXEMPT(boot);

    Wires(const BootParts& plat, Ground& ground, std::unique_ptr<ModeWires> mode_slice) noexcept;

    xthread::PauseLatches pauses;
    SeatOutcomes outcomes;
    DeviceWires device;
    InputWires input;
    DiscWires disc;
    NicWires nic;
    CaptureWires capture;
    SurfaceWires surface;
    PcmWires pcm;
    ReplayWires replay;
    RecorderWires rec;

    ZoneKick zone_kick;

    std::unique_ptr<ModeWires> mode;
};

}
