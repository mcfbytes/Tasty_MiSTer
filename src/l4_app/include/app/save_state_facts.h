// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"

namespace mister::app {

struct SaveStateFacts {
    TASTY_SEAT_EXEMPT(const_shared);
    proto::ActKey answered{};
    infra::Tally saves_written{};
    infra::Tally refusals{};
    infra::Tally write_failures{};
    infra::Tally prime_aborts{};
    bool live = false;
};

static_assert(std::is_trivially_copyable_v<SaveStateFacts>);

using SaveStateFactsCell = xthread::Telemetry<SaveStateFacts, SeatTag::Ui>;

}
