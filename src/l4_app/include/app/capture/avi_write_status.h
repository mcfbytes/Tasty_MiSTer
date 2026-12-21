// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/capture/rec_write_status.h"
#include "app/capture/segment_index.h"
#include "app/types.h"
#include "infra/errno.h"
#include "infra/error.h"
#include "infra/json_out.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"

namespace mister::app::capture {

struct AviWriteStatus {
    ControlGeneration gen{};
    RecWriteState state = RecWriteState::Idle;
    std::uint8_t pad_ = 0;
    infra::Errno err{};
    SegmentIndex segment{};
    std::uint16_t segments = 0;
    infra::Tally frames{};
    infra::Tally dropped{};
    infra::Tally header_rewrites{};
    infra::Tally syncs{};
    std::uint64_t bytes = 0;
};

constexpr void to_json(infra::JsonOut& o, const AviWriteStatus& a) noexcept {
    o.field("seg", a.segment);
    o.field("segs", a.segments);
    o.field("avi_frames", a.frames);
    o.field("avi_drop", a.dropped);
    o.field("avi_bytes", a.bytes);
    o.field("avi_err", a.err);
}

using AviWriteStatusCell = xthread::Telemetry<AviWriteStatus, SeatTag::RecWrite>;

}
