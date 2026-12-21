// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "cores/cd_drive_state.h"
#include "cores/types.h"
#include "infra/tally.h"
#include "svc/types.h"

namespace mister::cores {

struct CdFlow {
    infra::Tally waits{};
    infra::Tally cdda_sectors{};

    infra::Tally data_sectors{};
    infra::Tally idle_ticks{};

    infra::Tally gated_ticks{};

    CdDriveState drive_state = CdDriveState::NoDisc;
    svc::TrackIndex drive_track{};
    HeadLba drive_lba{};

    HeadLba drive_audio_lba{};

    infra::Tally substitutes{};
    infra::Tally subcode_substitutes{};
    infra::Tally not_resident{};
    bool drive_is_data = true;

    infra::Tally busy_ticks{};
    infra::Tally egress_abandons{};
};

}
