// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/input/input_gates_cell.h"
#include "app/capture/bmp_encoder.h"
#include "app/capture/png_encoder.h"
#include "app/prelude_stats.h"

#include "app/cmd_fifo.h"
#include "reactor/frame_clock.h"
#include "reactor/round_timing.h"
#include "reactor/round_trace.h"
#include "app/mgl_pump.h"
#include "app/ui_page_record.h"
#include "app/doorbell_cell.h"
#include "app/event.h"
#include "app/diag_counters.h"
#include "app/ladder_cell.h"
#include "app/fallback_counts.h"
#include "app/core_builder.h"
#include "app/sector_grant.h"
#include "app/sector_route.h"
#include "app/osd_route.h"
#include "app/pad_route.h"
#include "app/sys_route.h"
#include "app/load_window_counts.h"
#include "app/video_pump.h"
#include "app/capture/avi_write_status.h"
#include "app/capture/encode_status.h"
#include "app/capture/rec_write_status.h"
#include "app/capture/recorder_status.h"
#include "app/replay_status.h"
#include "app/hd/hd_osd_status.h"
#include "app/hd/hd_renderer_fault.h"
#include "diag_records.h"
#include "main_sess_cells.h"
#include "rt_evidence.h"
#include "sess_view.h"
#include "infra/prelude.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/diag_log.h"
#include "app/log_lane.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/xthread/rt_stats.h"
#include "infra/service_set.h"
#include "infra/xthread/wake_flag.h"
#include "hal/thread_map.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"
#include "svc/input_gates.h"
#include "svc/io_pass.h"

namespace mister::app {
class ScreenshotQueue;
class VideoWire;

namespace input {
class InputBuild;
struct InputSample;
}
}

namespace mister::app::capture {
class IFrameSource;
}

namespace mister::svc::disc {
class ChdPrefetch;
}

namespace mister::fw {

inline constexpr std::uint64_t kRssSoftCeilingBytes = 96ull * 1024 * 1024;

[[nodiscard]] constexpr std::uint64_t rss_ceiling_bytes(
    std::uint32_t capture_arena_kib,
    std::uint32_t chunk_arena_kib
) noexcept {
    return kRssSoftCeilingBytes
        + (static_cast<std::uint64_t>(capture_arena_kib) + chunk_arena_kib) * 1024u;
}

struct DiagStats {
    xthread::Counter drains{};
    xthread::Telemetry<std::uint64_t, SeatTag::Diag> heartbeat_last{};
    xthread::Counter heartbeat_stalls{};
    xthread::Telemetry<proto::FileSize, SeatTag::Diag> rss_bytes{};
    xthread::Counter rss_over_ceiling{};
};

class DiagSampler {
    TASTY_SEAT_RESIDENT(Diag);

public:
    static constexpr SeatTag kSeat = SeatTag::Diag;

    template <class T>
    using Main = xthread::Telemetry<T, SeatTag::Main>;

    struct DeviceCells {
        const xthread::Counter& mgl_row0;
        const Main<app::LoadWindowCounts>& window_counts;
        const app::BayCountsCell& bay_counts;
        const app::DiagCountersCell& diag;

        infra::OptRef<xthread::Telemetry<std::uint32_t, SeatTag::Diag>> diag_ask{};

        infra::OptRef<const app::LadderStateCell> ladder{};
        MainSessCells sess;
        const app::DoorbellStatsCell& doorbell;
        const reactor::RoundTimingCell& round_timing;
        reactor::RoundTraceLane& round_traces;
        infra::OptRef<const reactor::FrameCell> frames{};
        app::ScreenshotQueue& screenshots;
        infra::OptRef<const app::SectorRouteCell> sector_route{};
        infra::OptRef<const app::OsdRouteCell> osd_route{};
        infra::OptRef<const app::SysRouteCell> sys_route{};
        infra::OptRef<const app::SectorLeaseCell> sector_lease{};
        infra::OptRef<const app::OsdLeaseCell> osd_lease{};
        infra::OptRef<const app::SysLeaseCell> sys_lease{};
        infra::OptRef<const svc::IoPassCell> io_pass{};
        infra::OptRef<const app::PadRouteCell> pad_route{};
        infra::OptRef<const app::PadLeaseCell> pad_lease{};
        infra::OptRef<app::MainLogLane> main_log{};
    };

    struct Sources {
        infra::OptRef<const app::CmdFifoCell> fifo{};
        infra::OptRef<const app::MglPumpCell> mgl{};
        DeviceCells device;
        const app::VideoStatsCell& video_stats;
        const app::VideoGeometryCell& video_geometry;
        const app::VideoWire& video_wire;
        const xthread::Telemetry<app::PreludeStats, SeatTag::Ui>& prelude_stats;
        infra::OptRef<const app::UiPageCell> ui_pages{};
        infra::OptRef<const app::hd::HdOsdStatusCell> hd{};
        infra::OptRef<const app::hd::HdFatalCell> hd_fatal{};
        const app::ReplayStatusCell& replay;
        const app::capture::RecorderStatusCell& rec_capture;
        const app::capture::EncodeStatusCell& rec_encode;
        const app::capture::RecWriteStatusCell& rec_write;
        const app::capture::AviWriteStatusCell& rec_avi;
    };

    struct Services {
        infra::OptRef<app::capture::IFrameSource> frame_source{};
        infra::OptRef<const app::input::InputSample> input_sample{};
        infra::OptRef<app::input::InputBuild> input_build{};
        infra::OptRef<const svc::disc::ChdPrefetch> prefetch{};
    };

    struct Wiring {
        xthread::RtStats& stats;
        const app::EventQueue<SeatTag::RT>& events;
        const Main<RtEvidence>& ev;
        const xthread::WakeFlag& quiescing;
        xthread::DiagLog& diag;
        app::LogLane& rt_lane;
    };

    DiagSampler(const Wiring& wiring, const Sources& sources, const Services& services) noexcept;

    DiagSampler(const DiagSampler&) = delete;
    DiagSampler& operator=(const DiagSampler&) = delete;

    [[nodiscard]] Ex<void> open_diag(const char* path) noexcept { return diag_.open(path); }

    const xthread::DiagLog& diag() const noexcept { return diag_; }

    app::LogLane* rt_log_lane() noexcept { return &lane_rt_; }

    void set_screenshot_dir(std::string dir) noexcept { shot_dir_ = std::move(dir); }

    void drain_screenshots() noexcept;

    std::uint32_t screenshots_written() const noexcept { return shots_written_; }

    std::uint32_t screenshots_failed() const noexcept { return shots_failed_; }

    void set_sample_period(std::chrono::milliseconds period) noexcept { sample_ms_ = period; }

    [[nodiscard]] std::chrono::milliseconds sample_period() const noexcept { return sample_ms_; }

    const DiagStats& stats() const noexcept { return diag_stats_; }

    static constexpr std::size_t kRtstatsWorstCase = 4012;

    static constexpr std::size_t kSessWorstCase = infra::json_record_worst(
        SessRecord::kKey,
        infra::json_worst_len<SessView>()
    );

    static constexpr std::size_t kDiagLineCeiling = xthread::DiagLog::kMaxLine - 1;

    void sample(bool stopping) noexcept;

    void answer() noexcept;

    void render_final() noexcept;

    struct RssSample {
        proto::FileSize rss_bytes{};
        proto::FileSize ceiling_bytes{};

        [[nodiscard]] constexpr bool over() const noexcept { return rss_bytes > ceiling_bytes; }
    };

    [[nodiscard]] std::uint64_t rss_ceiling_now() const noexcept;

    void observe_rss(RssSample reading) noexcept;
    static constexpr unsigned kRssOverSamples = 2;

    void on(const app::LogRec::DeadlineMiss& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::SessionTransition& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::StagingRung& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::CoreLoad& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::CoreUnload& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::Mount& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::Unmount& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::Refusal& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::RingLoss& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::DoorbellBound& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::DoorbellPolling& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::PhaseTolerated& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::ConfStrArrived& a, const app::LogRec::Head& h) noexcept;
    void misrouted(const app::LogRec& r) noexcept;

    void on(const reactor::RoundTrace::SlowSteady& a) noexcept;
    void on(const reactor::RoundTrace::SlowLifecycle& a) noexcept;
    void misrouted(const reactor::RoundTrace& r) noexcept;

    static constexpr std::chrono::seconds kTraceWindow{1};

    struct TraceBytes {
        std::uint64_t v = 0;

        [[nodiscard]] constexpr TraceBytes plus(std::size_t line) const noexcept {
            return TraceBytes{v + line};
        }

        friend constexpr auto operator<=>(TraceBytes, TraceBytes) = default;
    };

    static constexpr TraceBytes kTraceBytesPerProcess{std::uint64_t{4} << 20};

    void preload_trace_bytes(TraceBytes spent) noexcept { trace_bytes_ = spent; }

    void preload_trace_window(reactor::MonoInstant start) noexcept { trace_window_ = start; }

    [[nodiscard]] std::uint32_t log_misrouted() const noexcept { return log_misrouted_; }

private:
    struct CdInstruments {
        std::uint32_t deadline_misses = 0;
        ServiceSet deadline_slots{};
        std::uint32_t prefetch_state = 0;
        std::uint32_t hits = 0, misses = 0, decodes = 0;
        std::uint32_t seeks = 0, drops = 0, errors = 0;
        std::uint32_t decode_us = 0, evictions = 0;
    };

    CdInstruments cd_instruments() const noexcept;

    enum class RecordReason : std::uint8_t { Cmd, Alarm, Final };

    [[nodiscard]] static constexpr const char* name(RecordReason r) noexcept {
        switch (r) {
            case RecordReason::Cmd:
                return "cmd";
            case RecordReason::Alarm:
                return "alarm";
            case RecordReason::Final:
                return "final";
        }
        std::unreachable();
    }

    void render_records(RecordReason reason) noexcept;

    void render_rtstats(RecordReason reason, const app::DiagCounters& dc) noexcept;

    template <DiagRecord R>
    void emit_(const R& r, const RecordCtx& ctx) noexcept;

    void render_log_rec(const app::LogRec& r) noexcept;
    void line_(
        app::LogRec::Kind k,
        const app::LogRec::Head& h,
        std::uint32_t a,
        std::uint32_t b
    ) noexcept;

    struct LogWords {
        infra::DecimalText a;
        infra::DecimalText b;
    };

    void line_(app::LogRec::Kind k, const app::LogRec::Head& h, const LogWords& w) noexcept;
    void line_(
        app::LogRec::Kind k,
        const app::LogRec::Head& h,
        std::chrono::duration<std::uint32_t, std::nano> a,
        ServiceSlot slot
    ) noexcept;
    void line_(app::LogRec::Kind k, const app::LogRec::Head& h, proto::SlotIndex slot) noexcept;

    void drain_log_lane() noexcept;

    void drain_round_traces() noexcept;
    void render_trace_(reactor::RoundTrace::Kind k, const reactor::RoundTrace::Round& r) noexcept;
    void voice_trace_drops_() noexcept;

    struct TraceDrops {
        std::uint32_t drops = 0;
        std::uint32_t voiced_drops = 0;

        [[nodiscard]] constexpr TraceDrops added() const noexcept {
            if (drops == std::numeric_limits<std::uint32_t>::max())
                return *this;
            return TraceDrops{drops + 1u, voiced_drops};
        }

        [[nodiscard]] constexpr bool moved() const noexcept { return drops != voiced_drops; }

        [[nodiscard]] constexpr TraceDrops voiced() const noexcept {
            return TraceDrops{drops, drops};
        }
    };

    struct TraceKindDrops {
        TraceDrops lane{};
        TraceDrops budget{};
        TraceDrops cap{};
    };

    static constexpr std::array kTraceKinds{
        reactor::RoundTrace::Kind::SlowSteady,
        reactor::RoundTrace::Kind::SlowLifecycle
    };
    static_assert(kTraceKinds.size() == reactor::RoundTraceLane::kKinds, "every kind voiced");

    void voice_trace_(const char* src, reactor::RoundTrace::Kind k, TraceDrops d) noexcept;

    struct TraceLines {
        std::uint32_t v = 0;

        [[nodiscard]] constexpr TraceLines next() const noexcept { return TraceLines{v + 1u}; }

        friend constexpr auto operator<=>(TraceLines, TraceLines) = default;
    };

    static constexpr TraceLines kTraceLinesPerWindow{16};

    using LossCounts = std::array<std::uint32_t, infra::ordinal(app::LogRec::Kind::kCount)>;

    using LossMoves = std::
        array<std::optional<std::uint32_t>, infra::ordinal(app::LogRec::Kind::kCount)>;

    struct LossWatch {
        TASTY_SEAT_RESIDENT(Diag);

        LossCounts last{};

        [[nodiscard]] LossMoves moved(const LossCounts& losses) noexcept {
            LossMoves out{};
            for (std::size_t k = 0; k < last.size(); ++k) {
                if (losses[k] == last[k])
                    continue;
                last[k] = losses[k];
                out[k] = losses[k];
            }
            return out;
        }
    };

    enum class LogLaneId : std::uint8_t { Rt, Main };

    [[nodiscard]] static constexpr const char* name(LogLaneId l) noexcept {
        switch (l) {
            case LogLaneId::Rt:
                return "log";
            case LogLaneId::Main:
                return "log_main";
        }
        std::unreachable();
    }

    void voice_log_losses_(const LossMoves& moved, LogLaneId lane) noexcept;

    std::uint64_t rt_evidence_mask() const noexcept;
    unsigned rt_name_mask() const noexcept;
    unsigned rt_first_errno() const noexcept;

    xthread::RtStats& stats_;
    const app::EventQueue<SeatTag::RT>& events_;

    const Main<RtEvidence>& ev_cell_;
    Main<RtEvidence>::Reader ev_reader_{};

    RtEvidence ev_{};
    const xthread::WakeFlag& quiescing_;

    const app::VideoWire& video_wire_;
    const xthread::Telemetry<app::PreludeStats, SeatTag::Ui>& prelude_stats_;
    infra::OptRef<app::input::InputBuild> input_build_{};
    infra::OptRef<const app::input::InputSample> input_{};

    app::input::InputGatesCell::Reader gates_reader_{};
    svc::InputGates gates_seen_{};
    infra::OptRef<const svc::disc::ChdPrefetch> prefetch_{};

    infra::OptRef<const reactor::FrameCell> frames_{};
    app::ScreenshotQueue& shots_;
    app::capture::PngEncoder png_;
    app::capture::BmpEncoder bmp_;

    infra::OptRef<app::capture::IFrameSource> frame_src_{};
    std::string shot_dir_;
    std::uint32_t shots_written_ = 0;
    std::uint32_t shots_failed_ = 0;
    infra::OptRef<const app::CmdFifoCell> fifo_stats_{};
    infra::OptRef<const app::MglPumpCell> mgl_stats_{};
    const xthread::Counter& mgl_row0_;
    const xthread::Telemetry<app::LoadWindowCounts, SeatTag::Main>& window_counts_;
    const app::VideoStatsCell& video_stats_;
    const app::VideoGeometryCell& video_geo_;
    const app::DiagCountersCell& diag_cell_;

    infra::OptRef<xthread::Telemetry<std::uint32_t, SeatTag::Diag>> diag_ask_;

    infra::OptRef<const app::LadderStateCell> ladder_;
    const app::capture::RecorderStatusCell& rec_capture_;
    const app::capture::EncodeStatusCell& rec_encode_;
    const app::DoorbellStatsCell& doorbell_cell_;
    const reactor::RoundTimingCell& round_timing_;
    reactor::RoundTraceLane& round_traces_;
    reactor::RoundTraceLane::Consumer trace_rx_;
    reactor::MonoInstant trace_window_{};
    TraceLines trace_spent_{};
    TraceBytes trace_bytes_{};
    std::array<TraceKindDrops, reactor::RoundTraceLane::kKinds> trace_drops_{};
    TraceDrops trace_misroutes_{};
    infra::OptRef<const app::UiPageCell> ui_pages_{};
    xthread::DiagLog& diag_;
    app::LogLane& lane_rt_;
    app::LogLane::Consumer log_rx_;
    infra::OptRef<app::MainLogLane> lane_main_{};
    app::MainLogLane::Consumer main_rx_;

    std::array<LossWatch, 2> loss_watch_{};
    std::uint32_t log_misrouted_ = 0;
    std::uint32_t last_log_misrouted_ = 0;
    std::uint32_t diag_seq_ = 0;

    unsigned unchanged_streak_ = 0;
    std::uint32_t last_dump_ = 0;
    std::uint32_t last_ev_loss_[app::EventQueue<SeatTag::RT>::kKinds] = {};
    std::uint64_t heartbeat_prev_ = 0;
    std::uint32_t last_hb_stalls_ = 0;
    std::uint32_t last_rss_over_ = 0;
    unsigned rss_over_streak_ = 0;
    std::uint32_t last_spin_ = 0;
    std::array<std::uint32_t, infra::ordinal(xthread::RtStats::Ring::kCount)> last_ring_{};
    std::uint32_t last_dlm_ = 0;
    DiagRecords records_;
    DiagStats diag_stats_{};
    std::chrono::milliseconds sample_ms_{std::chrono::seconds{1}};
};

}
