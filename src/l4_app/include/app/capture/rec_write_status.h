// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/types.h"
#include "infra/errno.h"
#include "infra/error.h"
#include "infra/json_out.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"

namespace mister::app::capture {

enum class RecWriteState : std::uint8_t { Idle, Open, Failed, Closed };

struct RecWriteStatus {
    ControlGeneration gen{};
    RecWriteState state = RecWriteState::Idle;
    std::uint8_t pad_ = 0;
    infra::Errno err{};
    infra::Tally rows{};
    infra::Tally dropped{};
    infra::Tally syncs{};
    std::uint64_t bytes = 0;
};

constexpr void to_json(infra::JsonOut& o, const RecWriteStatus& w) noexcept {
    o.field("written", w.rows);
    o.field("wdrop", w.dropped);
    o.field("wbytes", w.bytes);
    o.field("werr", w.err);
}

using RecWriteStatusCell = xthread::Telemetry<RecWriteStatus, SeatTag::RecWrite>;

}
