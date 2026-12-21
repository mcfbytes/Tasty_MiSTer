// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/tally.h"

namespace mister::cores {

struct ManifestCounts {
    infra::Tally sent{};
    infra::Tally discarded{};
    infra::Tally ddr_refusals{};
    infra::Tally staged{};
    infra::Tally repeat_refusals{};
    infra::Tally nvram_loads{};
};

}
