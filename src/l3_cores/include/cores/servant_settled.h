// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/percent.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"

namespace mister::cores {

struct ServantSettled {
    TASTY_SEAT_EXEMPT(const_shared);
    proto::ActKey key{};
    std::optional<infra::Percent> saving{};
    infra::Tally failed{};

    friend constexpr bool operator==(const ServantSettled&, const ServantSettled&) = default;
};

using ServantSettledCell = xthread::Telemetry<ServantSettled, SeatTag::Pcm>;

}
