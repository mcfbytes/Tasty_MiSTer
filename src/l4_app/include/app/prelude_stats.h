// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"
#include "proto/window_fails.h"

namespace mister::app {

enum class PreludeStep : std::uint8_t { Idle, Owed, AwaitFltNum, Streaming, AwaitTail, Done };

struct PreludeStats {
    infra::Tally arms{};
    infra::Tally completions{};
    infra::Tally steps{};
    infra::Tally chunks{};
    infra::Tally coeff_words{};
    infra::Tally parked{};
    infra::Tally barrier_waits{};
    infra::Tally barrier_timeouts{};
    infra::Tally errors{};
    infra::Tally coeff_skips{};
    infra::Tally afilter_skips{};
    proto::ReplyWord flt_flags{};
    proto::ReplyWord fb_ack{};
    proto::ReplyWord hdmi_int{};
    proto::ReplyWord gamma_cap{};
    proto::ReplyWord af_flags{};
    proto::ReplyWord sm_cap{};

    proto::WindowFails tail_fail{};
    PreludeStep step = PreludeStep::Idle;
};

static_assert(std::is_trivially_copyable_v<PreludeStats>);

using PreludeStatsCell = xthread::Telemetry<PreludeStats, SeatTag::Ui>;

}
