// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/core_notice.h"
#include "app/file_tx_level.h"
#include "app/load_window_map.h"
#include "hal/fpga_aperture.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_main.h"
#include "os/clock.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

struct RungEdges {
    TASTY_SEAT_RESIDENT(Main);

    const FileTxLevelCell& level;
    const ILoadWindowMap<seat_owner::Main>& window_map;
    hal::FpgaAperture aperture;
    const svc::Vfs& vfs;
    const os::IClock& clock;
    CoreNoticeCell& notices;
};

}
