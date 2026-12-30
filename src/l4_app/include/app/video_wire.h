// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "app/delivered.h"
#include "app/link_op_ctx.h"
#include "app/staged_frame.h"
#include "app/types.h"
#include "app/video_wire_cells.h"
#include "app/prelude_level.h"
#include "hal/board_fleet.h"
#include "hal/link_timing.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "infra/xthread/wake_flag.h"
#include "os/raw_monotonic_clock.h"
#include "proto/conf_switches.h"
#include "proto/link/frame_route.h"
#include "proto/link/link.h"
#include "proto/link/wire.h"
#include "proto/link_event.h"
#include "proto/link_op.h"
#include "proto/link_port.h"
#include "proto/link_router.h"
#include "reactor/tick.h"
#include "svc/video/filter_resend.h"
#include "svc/video/geometry_gate.h"
#include "svc/video/scaling_policy.h"

namespace mister::app {

class VideoWire final : public svc::video::IFilterResend {
    TASTY_SEAT_RESIDENT(RT);

public:
    struct Wiring {
        VideoWireCells& cells;
        proto::ILinkRouter& replies;
    };

    static constexpr std::chrono::milliseconds kSettleBound{2000};
    static constexpr std::chrono::milliseconds kGeoFirstPeriod{1000};
    static constexpr std::chrono::milliseconds kGeoPeriod{500};

    using Port = proto::LinkPort<proto::LinkEvent::FrameReply>;

    explicit VideoWire(Wiring w) noexcept : cells_(w.cells), replies_(w.replies) {}

    VideoWire(const VideoWire&) = delete;
    VideoWire& operator=(const VideoWire&) = delete;

    using Result = Delivered;

    [[nodiscard]] Delivered on(
        const proto::LinkOp::StagedFrame& op,
        const LinkOpCtx& ctx,
        proto::link::Wire& wire
    ) noexcept;
    [[nodiscard]] Delivered misrouted(
        const proto::LinkOp& op,
        const LinkOpCtx& ctx,
        proto::link::Wire& wire
    ) noexcept;

    void bind_core(
        CoreEdgeSeq seq,
        proto::BindGeneration gen,
        os::RawMonotonicClock::time_point now
    ) noexcept;

    void take_ui_cells() noexcept;

    [[nodiscard]] bool prelude_settled(os::RawMonotonicClock::time_point now) noexcept;

    void on_rt_round(proto::link::Link& link, std::int64_t now_ns);

    svc::video::ScalingPolicy policy() const noexcept { return policy_; }

    void reset_geometry(CoreEdgeSeq core_seq) noexcept;

    static constexpr std::chrono::nanoseconds kRoundBudgetNs{reactor::kTickNs / 2};

    void set_key_map(proto::ConfSwitches conf) noexcept {
        tail_but_sw_ = conf.with_buttons(tail_but_sw_.buttons());
    }

    [[nodiscard]] proto::ConfSwitches key_map() const noexcept { return tail_but_sw_; }

    bool update_but_sw(proto::link::Wire& wire, hal::ButtonMask buttons, bool osd_visible) noexcept;

    void bind_frames(infra::OptRef<proto::link::FrameRoute> frames) noexcept { frames_ = frames; }

    infra::Tally but_sw_writes() const noexcept { return but_sw_writes_; }

    infra::Tally but_sw_errors() const noexcept { return but_sw_errors_; }

    bool plan_filter_send(const svc::video::VideoSample& s, bool resend) override;

private:
    struct FrameArms {
        using Result = Delivered;
        proto::link::Wire& wire;
        VideoWire& self;
        const proto::LinkOp::StagedFrame& op;

        void answer_(
            proto::LinkEvent::ReplyWindow w,
            proto::WindowFails fails,
            proto::ReplyWord word
        ) noexcept;

        void fbuf_probe_(proto::link::Link& link, hal::LinkWord word0) noexcept;

        void answer_mode_(proto::link::Link& l) noexcept;

        [[nodiscard]] Delivered on(const StagedFrame::Mode& m) noexcept;
        [[nodiscard]] Delivered on(const StagedFrame::ModeInBlock& m) noexcept;
        [[nodiscard]] Delivered on(const StagedFrame::FbufProbes& f) noexcept;
        [[nodiscard]] Delivered on(const StagedFrame::FbufProbe& f) noexcept;
        [[nodiscard]] Delivered on(const StagedFrame::FilterMode& m) noexcept;
        [[nodiscard]] Delivered on(const StagedFrame::CoeffChunk& c) noexcept;
        [[nodiscard]] Delivered on(const StagedFrame::ShadowMask& s) noexcept;
        [[nodiscard]] Delivered on(const StagedFrame::AudioTail& t) noexcept;
        [[nodiscard]] Delivered on(const StagedFrame::ScalingPair& p) noexcept;
        [[nodiscard]] Delivered on(const StagedFrame::AudVol& a) noexcept;
        [[nodiscard]] Delivered on(const StagedFrame::AfilterPush& a) noexcept;
        [[nodiscard]] Delivered on(const StagedFrame::TableChunk& t) noexcept;
        [[nodiscard]] Delivered misrouted(const StagedFrame& f) noexcept;
    };

    [[nodiscard]] Delivered run_frame_(
        const StagedFrame& f,
        const proto::LinkOp::StagedFrame& op,
        proto::link::Wire& wire
    ) noexcept;

    VideoWireCells& cells_;
    Port replies_;

    proto::BindGeneration bound_{};
    bool bound_once_ = false;
    os::RawMonotonicClock::time_point bound_at_{};
    bool settle_bound_fired_ = false;
    PreludeLevel level_{};
    xthread::Telemetry<PreludeLevel, SeatTag::Ui>::Reader level_seen_{};

    CoreEdgeSeq geo_core_seq_{};

    ResendSeq filter_seq_{};
    ResendSeq scaling_seq_{};

    xthread::Telemetry<svc::video::ScalingPolicy, SeatTag::Ui>::Reader policy_seen_{};
    svc::video::ScalingPolicy policy_{};
    xthread::WakeFlag::Cursor force_seen_{};

    svc::video::GeometryGate geo_gate_{};

    [[nodiscard]] proto::ConfSwitches on_wire_(proto::ConfSwitches w) const noexcept;

    proto::ConfSwitches tail_but_sw_{};
    proto::ConfSwitches but_sw_sent_{};
    infra::OptRef<proto::link::FrameRoute> frames_{};
    [[nodiscard]] Ex<void> emit_but_sw_(proto::link::Wire& wire, proto::ConfSwitches word) noexcept;
    proto::ConfSwitches but_sw_shadow_{};
    bool but_sw_seen_ = false;
    infra::Tally but_sw_writes_{};
    infra::Tally but_sw_errors_{};

    std::optional<os::RawMonotonicClock::time_point> geo_next_{};
    bool geo_force_next_ = true;
};

consteval bool coeff_chunk_fits_every_board() {
    return hal::every_measured_timing([](const hal::LinkTimingValues& t) consteval {
        const std::int64_t beats = std::int64_t{kCoeffChunkWords} + 1;
        return t.beat_ns * beats <= VideoWire::kRoundBudgetNs;
    });
}

static_assert(
    coeff_chunk_fits_every_board(),
    "S3 chunk must leave half the 1 ms executive round free"
);

}
