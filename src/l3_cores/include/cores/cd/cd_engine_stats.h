// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/tally.h"

namespace mister::cores::cd {

struct CdEngineStats {
    infra::Tally crc_faults{};
    infra::Tally flow_waits{};
    infra::Tally cdda_sectors{};
    infra::Tally data_sectors{};
    infra::Tally idle_ticks{};

    infra::Tally substitutes{};

    infra::Tally subcode_substitutes{};

    infra::Tally busy_ticks{};
};

}
