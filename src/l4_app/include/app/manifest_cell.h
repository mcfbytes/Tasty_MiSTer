// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "app/path_text.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"

namespace mister::app {

struct ManifestRel {
    TASTY_SEAT_EXEMPT(const_shared);
    proto::BindGeneration gen{};
    PathText rel{};
};

static_assert(std::is_trivially_copyable_v<ManifestRel>);

using ManifestCell = xthread::Telemetry<ManifestRel, SeatTag::Main>;

}
