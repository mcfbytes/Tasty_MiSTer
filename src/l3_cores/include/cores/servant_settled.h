// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"

namespace mister::cores {

struct ServantSettled {
    TASTY_SEAT_EXEMPT(const_shared);
    proto::ActKey key{};
};

using ServantSettledCell = xthread::Telemetry<ServantSettled, SeatTag::Pcm>;

}
