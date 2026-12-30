// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>

#include "app/link_tx_channel.h"
#include "app/staged_frame.h"
#include "app/types.h"
#include "app/video_wire_cells.h"
#include "app/bound_core.h"
#include "app/prelude_level.h"
#include "app/video_geo_latch.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/video/scaling_policy.h"
#include "svc/video/video_sample.h"
#include "svc/video/video_service.h"
#include "svc/video/video_wire_emit.h"

namespace mister::app {

class VideoStager final : public svc::video::VideoService::IResolutionSampler {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::size_t kWords = svc::video::kVideoWireWords;

    static constexpr std::size_t kFramesInFlight = 16;

    struct Wiring {
        VideoWireCells& cells;
        LinkTxChannel<SeatTag::Ui>& link_tx;
    };

    explicit VideoStager(Wiring w) noexcept : cells_(w.cells), link_tx_(w.link_tx) {}

    VideoStager(const VideoStager&) = delete;
    VideoStager& operator=(const VideoStager&) = delete;

    [[nodiscard]] Ex<void> stage(const StagedFrame& f, proto::BindGeneration core);

    [[nodiscard]] bool may_stage() const noexcept {
        return link_tx_.ring().size() < kFramesInFlight;
    }

    [[nodiscard]] std::optional<BoundCore> bound_core() const noexcept;

    void publish_prelude_level(PreludeLevel l) noexcept { cells_.level.publish(l); }

    [[nodiscard]] proto::StageGen staged_generation() const noexcept { return gen_; }

    [[nodiscard]] Ex<svc::video::VideoSample> sample() override;

    [[nodiscard]] CoreEdgeSeq sampled_core_seq() const noexcept { return sampled_seq_; }

    void publish_policy(const svc::video::ScalingPolicy& p) noexcept { cells_.policy.publish(p); }

    void request_force() noexcept override {
        TASTY_SEAT_BODY(VideoStager);
        cells_.force.request();
    }

    [[nodiscard]] std::optional<VideoGeoLatch> geo_latch() const noexcept;

    [[nodiscard]] svc::video::ScalingPolicy published_policy() const noexcept;

private:
    VideoWireCells& cells_;
    LinkTxChannel<SeatTag::Ui>& link_tx_;
    proto::StageGen gen_{};
    CoreEdgeSeq sampled_seq_{};
};

}
