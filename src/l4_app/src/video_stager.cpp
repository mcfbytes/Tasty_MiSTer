// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_stager.h"

#include "app/staged_frame_dispatch.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "proto/link_op.h"
#include "svc/video/video_wire_emit.h"

namespace mister::app {

namespace {

constexpr FrameWordCount kModeWordLimit{VideoStager::kWords};
constexpr FrameWordCount kChunkWordLimit{kCoeffChunkWords};

struct StageCheck {
    using Result = Ex<void>;

    [[nodiscard]] Ex<void> on(const StagedFrame::Mode& mode) const noexcept {
        if (mode.m.count.is_empty() || mode.m.count.exceeds(kModeWordLimit))
            return std::unexpected(mode.m.count.refusal(Errc::slot_range, ERR_SITE()));
        return {};
    }

    [[nodiscard]] Ex<void> on(const StagedFrame::CoeffChunk& chunk) const noexcept {
        if (chunk.count.exceeds(kChunkWordLimit))
            return std::unexpected(chunk.count.refusal(Errc::slot_range, ERR_SITE()));
        return {};
    }

    [[nodiscard]] Ex<void> on(const StagedFrame::TableChunk& table) const noexcept {
        if (table.count.exceeds(kChunkWordLimit)
            || !svc::video::table_admits(table.op, live_words(table)))
            return std::unexpected(table.count.refusal(Errc::slot_range, ERR_SITE()));
        return {};
    }

    [[nodiscard]] Ex<void> misrouted(const StagedFrame&) const noexcept { return {}; }
};

}

Ex<void> VideoStager::stage(const StagedFrame& f, proto::BindGeneration core) {

    StageCheck check{};
    if (auto legal = infra::dispatch<StagedFrameStageRoutes>(f, check); !legal) {
        cells_.staged_rejected.add();
        return legal;
    }

    const proto::StageGen gen = gen_.next();
    const proto::StageSlot slot = gen.slot_in(VideoWireCells::kTableSlots);

    cells_.table[slot].write(gen.stamp(), f);

    const proto::LinkOp::StagedFrame op{.slot = slot, .bind_gen = core, .gen = gen};
    if (!link_tx_.push(op)) {

        cells_.staged_rejected.add();
        return std::unexpected(gen.refusal(Errc::would_block, ERR_SITE()));
    }
    gen_ = gen;
    cells_.staged.add();
    return {};
}

std::optional<BoundCore> VideoStager::bound_core() const noexcept {

    const auto s = cells_.bound.sample();
    if (!s)
        return std::nullopt;
    return s.value;
}

Ex<svc::video::VideoSample> VideoStager::sample() {
    TASTY_SEAT_BODY(VideoStager);
    cells_.geo_reads.add();
    if (const auto s = cells_.geometry.sample()) {
        sampled_seq_ = s.value.core_seq;
        return s.value.sample;
    }
    return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
}

std::optional<VideoGeoLatch> VideoStager::geo_latch() const noexcept {
    const auto s = cells_.geometry.sample();
    if (!s)
        return std::nullopt;
    return s.value;
}

svc::video::ScalingPolicy VideoStager::published_policy() const noexcept {

    return cells_.policy.sample().value;
}

}
