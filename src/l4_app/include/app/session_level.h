// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/session_state.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

struct SessionLevel {
    TASTY_SEAT_EXEMPT(const_shared);
    SessionState state = SessionState::Boot;
    bool ever_ran = false;
    bool lane_stalled = false;

    [[nodiscard]] constexpr bool failed() const noexcept { return state == SessionState::Failed; }
};

using SessionLevelCell = xthread::Telemetry<SessionLevel, SeatTag::RT>;

}
