// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "app/staged_frame.h"
#include "app/bound_core.h"
#include "app/prelude_level.h"
#include "app/video_geo_latch.h"
#include "infra/cell_gen.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/seq_cell.h"
#include "infra/xthread/telemetry.h"
#include "infra/xthread/wake_flag.h"
#include "proto/link_op.h"
#include "proto/types.h"
#include "svc/video/picture_place.h"
#include "svc/video/scaling_policy.h"

namespace mister::app {

struct VideoWireCells {
    TASTY_SEAT_EXEMPT(boot);

    static constexpr std::size_t kSlots = proto::kLinkTxCapacity + 1;
    static_assert(
        kSlots == proto::kLinkTxCapacity + 1,
        "item / video-rule: the block table is sized ONE LARGER than "
        "the ring the index rides, because xthread::SpscRing::pop frees "
        "the seat BEFORE the frame reads the block — the block outlives "
        "the op. Equal-sized re-opens the tear; smaller re-opens "
        "the aliasing gap. It is anchored to the ring the index actually "
        "rides, not to any other ring that happens to be the same size."
    );
    static_assert(kSlots <= 256, "LinkOp::slot is a uint8_t");

    static constexpr proto::StageSlot kTableSlots{kSlots};

    using Block = xthread::SeqCell<StagedFrame>;

    VideoWireCells() = default;
    VideoWireCells(const VideoWireCells&) = delete;
    VideoWireCells& operator=(const VideoWireCells&) = delete;

    infra::IndexedArray<Block, kSlots, proto::StageSlot> table{};
    xthread::Telemetry<PreludeLevel, SeatTag::Ui> level{};
    xthread::Telemetry<svc::video::ScalingPolicy, SeatTag::Ui> policy{};
    xthread::WakeFlag force{};
    xthread::Counter staged{};
    xthread::Counter staged_rejected{};
    xthread::Counter geo_reads{};

    xthread::Telemetry<BoundCore, SeatTag::RT> bound{};
    xthread::Telemetry<VideoGeoLatch, SeatTag::RT> geometry{};

    svc::video::PlaceReportCell place{};
    xthread::Counter geo_rounds{};
    xthread::Counter geo_samples{};
    xthread::Counter geo_changes{};
    xthread::Counter geo_resends{};
    xthread::Counter geo_errors{};
    xthread::Counter geo_late{};
    xthread::Counter emitted{};
    xthread::Counter stale{};
    xthread::Counter partial{};
    xthread::Counter emit_rejected{};
    xthread::Counter arm_fail{};
    xthread::Counter stale_core{};
    xthread::Counter reply_drops{};
    xthread::Counter settle_bound_fires{};

    struct GeoStats {
        infra::Tally rounds{};
        infra::Tally samples{};
        infra::Tally changes{};
        infra::Tally resends{};
        infra::Tally errors{};
        infra::Tally late{};
        infra::CellGen generation{};
        infra::Tally reads{};
        infra::Tally torn{};
    };

    [[nodiscard]] GeoStats geo_stats() const noexcept;

    struct Stats {
        infra::Tally staged{};
        infra::Tally emitted{};
        infra::Tally stale{};
        infra::Tally partial{};
        infra::Tally rejected{};
        infra::Tally staged_rejected{};
        infra::Tally emit_rejected{};
        infra::Tally arm_fail{};
        infra::Tally stale_core{};
        infra::Tally reply_drops{};
        infra::Tally settle_bound_fires{};
    };

    [[nodiscard]] Stats stats() const noexcept;
};

}
