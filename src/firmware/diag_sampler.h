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
#include "app/disk_lane_route.h"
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
#include "log_lane_drain.h"
#include "main_sess_cells.h"
#include "round_trace_voice.h"
#include "screenshot_drain.h"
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
#include "infra/tally.h"
#include "infra/xthread/wake_flag.h"
#include "hal/thread_map.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"
#include "svc/input_gates.h"
#include "svc/io_pass.h"
#include "svc/save_stage_crossings.h"

namespace mister::app {
class ScreenshotQueue;
struct VideoWireCells;

namespace input {
class InputBuild;
class PadLights;
struct InputSample;
}
}

namespace mister::app::capture {
class IFrameSource;
}

namespace mister::svc::disc {
struct PrefetchWires;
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
        CarSources carriers{};
        CdSources cd_drives{};
        infra::OptRef<const app::DiskLaneRouteCell> disk_route{};
        infra::OptRef<const svc::SaveStageCell> save_stages{};
    };

    struct Sources {
        infra::OptRef<const app::CmdFifoCell> fifo{};
        infra::OptRef<const app::MglPumpCell> mgl{};
        DeviceCells device;
        const app::VideoStatsCell& video_stats;
        const app::VideoGeometryCell& video_geometry;
        const app::VideoWireCells& video_wire;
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
        infra::OptRef<app::input::PadLights> pad_lights{};
        infra::OptRef<const svc::disc::PrefetchWires> prefetch{};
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

    [[nodiscard]] LogLaneDrain& logs() noexcept { return logs_; }

    app::LogLane* rt_log_lane() noexcept { return &logs_.rt_lane(); }

    [[nodiscard]] infra::Tally log_misrouted() const noexcept { return logs_.misroutes(); }

    void latch_input() noexcept;

    void set_screenshot_dir(std::string dir) noexcept { shots_.set_dir(std::move(dir)); }

    [[nodiscard]] ScreenshotDrain& screenshots() noexcept { return shots_; }

    [[nodiscard]] RoundTraceVoice& traces() noexcept { return traces_; }

    void set_sample_period(std::chrono::milliseconds period) noexcept { sample_ms_ = period; }

    [[nodiscard]] std::chrono::milliseconds sample_period() const noexcept { return sample_ms_; }

    const DiagStats& stats() const noexcept { return diag_stats_; }

    static constexpr std::size_t kRtstatsWorstCase = 4029;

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

private:
    struct CdInstruments {
        std::uint32_t deadline_misses = 0;
        ServiceSet deadline_slots{};
        std::uint32_t prefetch_state = 0;
        infra::Tally hits{};
        infra::Tally misses{};
        infra::Tally decodes{};
        infra::Tally seeks{};
        infra::Tally drops{};
        infra::Tally errors{};
        std::uint32_t decode_us = 0;
        infra::Tally evictions{};
    };

    CdInstruments cd_instruments() const noexcept;
    void bound_diag_() noexcept;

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

    std::uint64_t rt_evidence_mask() const noexcept;
    unsigned rt_name_mask() const noexcept;
    unsigned rt_first_errno() const noexcept;

    xthread::RtStats& stats_;
    const app::EventQueue<SeatTag::RT>& events_;

    const Main<RtEvidence>& ev_cell_;
    Main<RtEvidence>::Reader ev_reader_{};

    RtEvidence ev_{};
    const xthread::WakeFlag& quiescing_;

    const app::VideoWireCells& video_wire_;
    const xthread::Telemetry<app::PreludeStats, SeatTag::Ui>& prelude_stats_;
    infra::OptRef<app::input::InputBuild> input_build_{};
    infra::OptRef<app::input::PadLights> pad_lights_{};
    infra::OptRef<const app::input::InputSample> input_{};

    app::input::InputGatesCell::Reader gates_reader_{};
    svc::InputGates gates_seen_{};
    infra::OptRef<const svc::disc::PrefetchWires> prefetch_{};

    infra::OptRef<const reactor::FrameCell> frames_{};
    ScreenshotDrain shots_;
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
    infra::OptRef<const app::UiPageCell> ui_pages_{};
    xthread::DiagLog& diag_;
    LogLaneDrain logs_;
    RoundTraceVoice traces_;
    bool diag_trim_refused_ = false;
    DiagSeq diag_seq_{};

    unsigned unchanged_streak_ = 0;
    std::uint32_t last_dump_ = 0;
    std::uint32_t last_ev_loss_[app::EventQueue<SeatTag::RT>::kKinds] = {};
    std::uint64_t heartbeat_prev_ = 0;
    infra::Tally last_hb_stalls_{};
    infra::Tally last_rss_over_{};
    unsigned rss_over_streak_ = 0;
    infra::Tally last_spin_{};
    std::array<std::uint32_t, infra::ordinal(xthread::RtStats::Ring::kCount)> last_ring_{};
    std::uint32_t last_dlm_ = 0;
    DiagRecords records_;
    DiagStats diag_stats_{};
    std::chrono::milliseconds sample_ms_{std::chrono::seconds{1}};
};

}
