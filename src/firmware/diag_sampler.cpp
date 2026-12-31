// SPDX-License-Identifier: GPL-3.0-or-later
#include "diag_sampler.h"

#include "infra/wired_end.h"
#include "rt_evidence.h"
#include "infra/seat.h"
#include "infra/errno.h"
#include "infra/xthread/diag_log_trim.h"
#include "rtstats_format.h"
#include "os/vm_status.h"

#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <limits>
#include <optional>
#include <tuple>
#include <utility>

#include "app/event.h"
#include "app/log_clock.h"
#include "app/video_wire_cells.h"
#include "infra/message_sum.h"
#include "infra/narrow_duration.h"
#include "app/capture/frame_source.h"
#include "app/input/input_stats.h"
#include "app/input/pad_lights.h"
#include "infra/prelude.h"
#include "svc/disc/prefetch_wires.h"
#include "svc/input/input_service_counts.h"

namespace mister::fw {

using infra::wired_end;

namespace {

using Ring = xthread::RtStats::Ring;

DiagRecords make_records(const DiagSampler::Sources& sources) noexcept {
    const DiagSampler::DeviceCells& d = sources.device;
    return DiagRecords{
        SessRecord{d.sess},
        BayRecord{
            d.bay_counts,
            d.sector_route,
            d.osd_route,
            d.sys_route,
            d.sector_lease,
            d.osd_lease,
            d.sys_lease,
            d.io_pass,
            d.pad_route,
            d.pad_lease,
            infra::OptRef{d.window_counts},
            d.save_stages
        },
        RndRecord{d.round_timing},
        TasRecord{sources.replay},
        RecRecord{sources.rec_capture, sources.rec_encode, sources.rec_write, sources.rec_avi},
        HdRecord{sources.hd},
        HdFatalRecord{sources.hd_fatal},
        RgRecord{sources.ui_pages},
        CarRecord{d.carriers},
        CdRecord{d.cd_drives},
        DlaneRecord{d.disk_route}
    };
}

[[nodiscard]] constexpr infra::Millis32 epoch_ms_of(const reactor::RoundTiming& t) noexcept {
    const std::uint64_t ms = std::chrono::floor<std::chrono::duration<std::uint64_t, std::milli>>(
                                 std::chrono::duration<std::uint64_t, std::nano>{t.epoch_ns}
    )
                                 .count();
    return infra::Millis32{app::sat_u32(ms)};
}

static_assert(
    epoch_ms_of(reactor::RoundTiming{.epoch_ns = 1'000'000}).count() == 1,
    "a millisecond is one millisecond, not a raw nano count"
);
static_assert(
    epoch_ms_of(reactor::RoundTiming{.epoch_ns = std::numeric_limits<std::uint64_t>::max()}).count()
        == std::numeric_limits<std::uint32_t>::max(),
    "the record's field saturates, as the %u slot requires"
);

}

DiagSampler::DiagSampler(
    const Wiring& wiring,
    const Sources& sources,
    const Services& services
) noexcept
    : stats_(wiring.stats),
      events_(wiring.events),
      ev_cell_(wiring.ev),
      quiescing_(wiring.quiescing),
      video_wire_(sources.video_wire),
      prelude_stats_(sources.prelude_stats),
      input_build_(services.input_build),
      pad_lights_(services.pad_lights),
      input_(services.input_sample),
      prefetch_(services.prefetch),
      frames_(sources.device.frames),
      shots_(sources.device.screenshots, services.frame_source),
      fifo_stats_(sources.fifo),
      mgl_stats_(sources.mgl),
      mgl_row0_(sources.device.mgl_row0),
      window_counts_(sources.device.window_counts),
      video_stats_(sources.video_stats),
      video_geo_(sources.video_geometry),
      diag_cell_(sources.device.diag),
      diag_ask_(sources.device.diag_ask),
      ladder_(sources.device.ladder),
      rec_capture_(sources.rec_capture),
      rec_encode_(sources.rec_encode),
      doorbell_cell_(sources.device.doorbell),
      round_timing_(sources.device.round_timing),
      ui_pages_(sources.ui_pages),
      diag_(wiring.diag),
      logs_(wiring.diag, wiring.rt_lane, sources.device.main_log),
      traces_(wiring.diag, sources.device.round_traces),
      records_(make_records(sources)) {}

std::uint64_t DiagSampler::rss_ceiling_now() const noexcept {
    app::capture::RecorderStatus cap{};
    app::capture::EncodeStatus enc{};
    const std::uint32_t cap_kib = rec_capture_.sample_into(cap) != 0 ? cap.arena_kib : 0;
    const std::uint32_t chunk_kib = rec_encode_.sample_into(enc) != 0 ? enc.video.arena_kib : 0;
    return rss_ceiling_bytes(cap_kib, chunk_kib);
}

void DiagSampler::observe_rss(RssSample reading) noexcept {
    diag_stats_.rss_bytes.publish(reading.rss_bytes);
    rss_over_streak_ = reading.over() ? rss_over_streak_ + 1 : 0;

    if (rss_over_streak_ == kRssOverSamples) {
        diag_stats_.rss_over_ceiling.add();
        std::fprintf(
            stderr,
            "memory use %s bytes is over the expected ceiling %s\n",
            reading.rss_bytes.text().c_str(),
            reading.ceiling_bytes.text().c_str()
        );
    }
}

void DiagSampler::latch_input() noexcept {
    if (input_build_)
        input_build_->latch_rules();
}

void DiagSampler::sample(bool stopping) noexcept {

    const std::uint64_t hb = stats_.heartbeat.load(std::memory_order_relaxed);
    const std::uint64_t prev = heartbeat_prev_;
    diag_stats_.heartbeat_last.publish(hb);
    heartbeat_prev_ = hb;

    if (!stopping && !quiescing_.ever_requested() && hb != 0 && hb == prev) {
        constexpr std::uint32_t kStallStreak = 2;
        if (++unchanged_streak_ >= kStallStreak) {
            diag_stats_.heartbeat_stalls.add();
            std::fprintf(
                stderr,
                "%s: executive heartbeat stalled at %llu\n",
                seat_name(kSeat),
                static_cast<unsigned long long>(hb)
            );
        }
    } else {
        unchanged_streak_ = 0;
    }

    const std::uint64_t ceiling = rss_ceiling_now();
    if (auto rss = os::read_vm_rss_bytes())
        observe_rss(
            RssSample{
                .rss_bytes = proto::FileSize::of(*rss),
                .ceiling_bytes = proto::FileSize{ceiling}
            }
        );

    if (prefetch_) {
        stats_.drops(Ring::prefetch).set(prefetch_->counters().drops);
    }

    stats_.drops(Ring::log).set(logs_.rt_lane().losses().total());

    diag_stats_.drains.add();

    if (diag_.is_open()) {
        bound_diag_();

        if (diag_ask_)
            diag_ask_->publish(diag_stats_.drains.get());

        const auto ev_now = events_.losses();
        for (std::size_t k = 0; k < app::EventQueue<SeatTag::RT>::kKinds; ++k) {
            const std::uint32_t l = ev_now.per_kind[k];
            if (l != last_ev_loss_[k]) {
                diag_.appendf(
                    "{\"t\":\"drops\",\"src\":\"event\","
                    "\"kind\":%u,\"n\":%u}",
                    static_cast<unsigned>(k),
                    l
                );
                last_ev_loss_[k] = l;
            }
        }

        logs_.drain();

        bool alarm = false;
        const infra::Tally hs{diag_stats_.heartbeat_stalls.get()};
        const infra::Tally ro{diag_stats_.rss_over_ceiling.get()};
        const infra::Tally spin{stats_.spin_timeouts.get()};
        if (hs != last_hb_stalls_) {
            last_hb_stalls_ = hs;
            alarm = true;
        }
        if (ro != last_rss_over_) {
            last_rss_over_ = ro;
            alarm = true;
        }
        if (spin != last_spin_) {
            last_spin_ = spin;
            alarm = true;
        }
        for (const Ring r : {Ring::cmd, Ring::event, Ring::prefetch, Ring::log}) {
            const std::size_t slot = infra::ordinal(r);
            const std::uint32_t n = stats_.drops(r).get();
            if (n != last_ring_[slot]) {
                last_ring_[slot] = n;
                alarm = true;
            }
        }

        std::uint32_t dlm = 0;
        for (const xthread::Counter& miss : stats_.deadline_miss) {
            dlm = app::sat_u32(std::uint64_t{dlm} + miss.get());
        }

        if (dlm > last_dlm_)
            alarm = true;
        last_dlm_ = dlm;
        if (alarm)
            render_records(RecordReason::Alarm);

        if (const std::uint32_t d = stats_.dump_requests.load(std::memory_order_relaxed);
            d != last_dump_) {
            last_dump_ = d;
            render_records(RecordReason::Cmd);
        }
    }

    if (input_build_)
        (void)input_build_->rebind_round();
    if (pad_lights_)
        pad_lights_->serve();

    shots_.drain();
}

void DiagSampler::bound_diag_() noexcept {
    const Ex<infra::ByteCount> cut = xthread::DiagLogTrim::run(diag_, xthread::kDiagLogBound);
    if (cut || diag_trim_refused_)
        return;
    diag_trim_refused_ = true;
    const std::string_view why = infra::errc_name(cut.error().code).value_or("unnamed");
    std::fprintf(
        stderr,
        "cannot trim the diag log: %.*s, detail %u\n",
        static_cast<int>(why.size()),
        why.data(),
        unsigned{cut.error().detail}
    );
}

void DiagSampler::answer() noexcept {
    if (diag_.is_open()) {
        traces_.drain(diag_seq_);
        if (const std::uint32_t d = stats_.dump_requests.load(std::memory_order_relaxed);
            d != last_dump_) {
            last_dump_ = d;
            render_records(RecordReason::Cmd);
        }
    }
    if (input_build_)
        (void)input_build_->rebind_on_core();
    if (pad_lights_)
        pad_lights_->serve();
    shots_.drain();
}

void DiagSampler::render_final() noexcept {
    if (!diag_.is_open())
        return;
    traces_.drain(diag_seq_);
    traces_.voice_drops();
    render_records(RecordReason::Final);
}

DiagSampler::CdInstruments DiagSampler::cd_instruments() const noexcept {
    CdInstruments c{};
    for (ServiceSlot i{}; i < ServiceSlot::end(); i = i.next()) {
        const std::uint32_t n = stats_.deadline_miss[i].get();
        if (n == 0)
            continue;
        c.deadline_slots = c.deadline_slots.with(i);

        c.deadline_misses = app::sat_u32(std::uint64_t{c.deadline_misses} + n);
    }
    if (prefetch_) {
        const svc::disc::PrefetchCounters p = prefetch_->counters();
        c.prefetch_state = std::to_underlying(p.state);
        c.hits = p.hits;
        c.misses = p.misses;
        c.decodes = p.decodes;
        c.seeks = p.seeks;
        c.drops = p.drops;
        c.errors = p.errors;
        c.decode_us = p.decode_us;
        c.evictions = p.evictions;
    }
    return c;
}

std::uint64_t DiagSampler::rt_evidence_mask() const noexcept {
    return fw::rt_evidence_mask(ev_);
}

unsigned DiagSampler::rt_name_mask() const noexcept {
    static_assert(hal::kThreadSeats <= 32, "rt.nm is one 32-bit word");
    unsigned m = 0;
    for (std::size_t i = 0; i < hal::kThreadSeats; ++i) {
        if (ev_.seats[i].name.applied)
            m |= (1u << i);
    }
    return m;
}

unsigned DiagSampler::rt_first_errno() const noexcept {
    return fw::rt_first_errno(ev_);
}

void DiagSampler::render_records(RecordReason reason) noexcept {

    if (auto fresh = ev_reader_.take_if_changed(ev_cell_))
        ev_ = *fresh;

    app::DiagCounters dc = diag_cell_.sample().value;

    {
        const app::LoadWindowCounts w = window_counts_.sample().value;
        dc.file_tx_window = w.windows;
        dc.file_tx_window_refusals = w.refusals;
        dc.file_tx_window_refusal_code = 0;
        if (w.refusal)
            dc.file_tx_window_refusal_code = errc_code(*w.refusal);
    }

    if (ladder_) {
        const app::LadderCell lad = ladder_->sample().value;
        dc.ladder_live = lad.live;
        dc.ladder_pc = lad.pc;
        dc.ladder_rungs = lad.report.rungs;
        dc.ladder_bytes = lad.report.bytes_downloaded;
        dc.ladder_assets = lad.report.assets_loaded;
        dc.ladder_asset_refusals = lad.report.asset_refusals;
        dc.ladder_bios_found = lad.report.bios_found;
        dc.ladder_disc_mounted = lad.report.disc_mounted;
        dc.ladder_save_mounted = lad.report.save_mounted;
    }
    render_rtstats(reason, dc);
    const RecordCtx ctx{dc};
    std::apply([&](const auto&... r) { (emit_(r, ctx), ...); }, records_);
    diag_seq_ = diag_seq_.next();
}

template <DiagRecord R>
void DiagSampler::emit_(const R& r, const RecordCtx& ctx) noexcept {
    static_assert(
        infra::json_record_worst(R::kKey, infra::json_worst_len<typename R::View>())
            <= kDiagLineCeiling,
        "a record's worst case must fit the xthread::DiagLog ceiling"
    );
    const std::optional<typename R::View> v = r.sample(ctx);
    if (!v)
        return;
    infra::JsonOut o;
    diag_seq_.open_record(o, R::kKey);
    to_json(o, *v);
    o.end_record();
    diag_.append(o);
}

void DiagSampler::render_rtstats(RecordReason reason, const app::DiagCounters& dc) noexcept {

    const app::DoorbellStats db = doorbell_cell_.sample().value;
    const std::uint32_t ev_lost_edge = app::delivery_losses(events_.losses(), app::Delivery::Edge);
    const std::uint32_t ev_lost = app::delivery_losses(events_.losses(), app::Delivery::Hint)
        + ev_lost_edge;
    const app::CmdFifoStats fs = (fifo_stats_) ? fifo_stats_->sample().value : app::CmdFifoStats{};
    const CdInstruments cd = cd_instruments();
    const app::capture::IFrameSource::Counts shot = shots_.source_counts();

    const app::VideoPumpStats vs = video_stats_.sample().value;
    const app::VideoGeometryRecord gr = video_geo_.sample().value;
    const app::VideoWireCells::Stats ws = video_wire_.stats();
    const app::VideoWireCells::GeoStats gs = video_wire_.geo_stats();
    const app::PreludeStats ps = prelude_stats_.sample().value;

    constexpr unsigned kRfSolve = 1u << 0;
    constexpr unsigned kRfZeroDivider = 1u << 1;
    constexpr unsigned kRfStage = 1u << 2;
    constexpr unsigned kRfStale = 1u << 3;
    constexpr unsigned kRfPartial = 1u << 4;
    constexpr unsigned kRfRejected = 1u << 5;
    constexpr unsigned kRfParseFallback = 1u << 6;
    constexpr unsigned kRfEmptySpec = 1u << 7;
    constexpr unsigned kRfFbCmdsDropped = 1u << 8;
    constexpr infra::Tally kNone{};
    const unsigned rf_bits = (vs.solve_failures != kNone ? kRfSolve : 0u)
        | (vs.zero_divider != kNone ? kRfZeroDivider : 0u)
        | (vs.stage_failures != kNone ? kRfStage : 0u)
        | (ws.stale != kNone ? kRfStale : 0u)
        | (ws.partial != kNone ? kRfPartial : 0u)
        | (ws.rejected != kNone ? kRfRejected : 0u)
        | (vs.parse_fallbacks != kNone ? kRfParseFallback : 0u)
        | (vs.empty_specs != kNone ? kRfEmptySpec : 0u)
        | (vs.fb_cmds_dropped != kNone ? kRfFbCmdsDropped : 0u);

    const infra::Tally video_refused = vs.solve_failures.pinned_sum(vs.zero_divider)
                                           .pinned_sum(vs.stage_failures)
                                           .pinned_sum(ws.stale)
                                           .pinned_sum(ws.partial)
                                           .pinned_sum(ws.rejected)
                                           .pinned_sum(vs.empty_specs);

    static_assert(
        DiagSampler::kRtstatsWorstCase <= DiagSampler::kDiagLineCeiling,
        "the rtstats record's worst case must fit the xthread::DiagLog "
        "ceiling — raise kMaxLine in infra/xthread/diag_log.h or narrow a "
        "field, never let the sink swap the record for a "
        "{\"t\":\"trunc\"} marker"
    );

    static_assert(
        std::string_view{kRtstatsReasonWorstCase}.size()
                >= std::string_view{name(RecordReason::Cmd)}.size()
            && std::string_view{kRtstatsReasonWorstCase}.size()
                >= std::string_view{name(RecordReason::Alarm)}.size()
            && std::string_view{kRtstatsReasonWorstCase}.size()
                >= std::string_view{name(RecordReason::Final)}.size(),
        "TASTY_RTSTATS_WORST_ARGS must budget every RecordReason name"
    );

    static_assert(reactor::round_bucket_edge_us(reactor::kRoundBuckets - 1) == 536871u);
    static_assert(infra::ordinal(reactor::RoundSegment::kCount) - 1 == 3u);
    static_assert(kMaxServices - 1 == 23u);
    static_assert(reactor::kRoundLifecycleAll.mask() == 7u);

    const bool have_input = input_.has_value();
    const app::input::InputBuild::Counts build_counts = (have_input && input_build_)
        ? input_build_->counts()
        : app::input::InputBuild::Counts{};
    const app::input::InputStats ips = app::input::collect_input_stats(
        have_input ? *input_ : app::input::InputSample{},
        build_counts
    );

    if (have_input && input_->gates) {
        if (const auto fresh = gates_reader_.take_if_changed(*input_->gates))
            gates_seen_ = *fresh;
    }
    const svc::InputGates g = gates_seen_;
    constexpr unsigned kGrabbed = 1u;
    constexpr unsigned kOsd = kGrabbed << 1;
    constexpr unsigned kLost = kOsd << 1;
    const unsigned gate_word = (g.grabbed ? kGrabbed : 0u)
        | (g.osd_visible ? kOsd : 0u)
        | (g.keys_lost ? kLost : 0u);
    static_assert(svc::kMaxPlayers == 6);
    const svc::input::InputServiceCounts& isc = ips.service;
    const auto [hash0, hash1, hash2, hash3, hash4, hash5] = svc::input::printed_hashes(isc.hashes);
    const app::MglPumpStats ms = (mgl_stats_) ? mgl_stats_->sample().value : app::MglPumpStats{};
    const std::uint32_t mgl_row0 = mgl_row0_.get();

    const app::UiPageRecord up = (ui_pages_) ? ui_pages_->sample().value : app::UiPageRecord{};

    const reactor::FrameRecord fr = (frames_) ? frames_->sample().value : reactor::FrameRecord{};

    const reactor::RoundTiming rnd = round_timing_.sample().value;

    diag_.appendf(
        TASTY_RTSTATS_FMT,
        diag_seq_.v,
        name(reason),
        static_cast<unsigned long long>(stats_.heartbeat.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(diag_stats_.drains.get()),
        diag_stats_.rss_bytes.sample().value.text().c_str(),
        diag_stats_.heartbeat_stalls.get(),
        diag_stats_.rss_over_ceiling.get(),
        stats_.drops(Ring::cmd).get(),
        stats_.drops(Ring::event).get(),
        stats_.drops(Ring::prefetch).get(),
        stats_.drops(Ring::log).get(),
        stats_.spin_timeouts.get(),
        static_cast<unsigned>(events_.depth()),
        ev_lost,
        ev_lost_edge,
        fs.reads.text().c_str(),
        fs.lines.text().c_str(),
        fs.unrouted.text().c_str(),
        fs.unrecognised.text().c_str(),
        static_cast<unsigned>(dc.ladder_live),
        dc.ladder_pc.text().c_str(),
        dc.ladder_rungs.text().c_str(),
        dc.ladder_bytes.text().c_str(),
        dc.ladder_assets.text().c_str(),
        static_cast<unsigned>(dc.ladder_bios_found),
        static_cast<unsigned>(dc.ladder_disc_mounted),
        static_cast<unsigned>(dc.ladder_save_mounted),
        vs.edges.text().c_str(),
        ws.staged.text().c_str(),
        ws.emitted.text().c_str(),
        ws.arm_fail.text().c_str(),
        video_refused.text().c_str(),
        rf_bits,
        static_cast<unsigned>(vs.last_mode_index.v),
        vs.last_fpix_khz,
        ps.fb_ack.text().c_str(),
        static_cast<unsigned>(gr.fb_en),
        static_cast<unsigned>(gr.valid),
        gr.res.text().c_str(),
        gr.width,
        gr.height,
        gs.samples.text().c_str(),
        gs.changes.text().c_str(),
        gs.resends.text().c_str(),
        gs.errors.text().c_str(),
        gs.late.text().c_str(),
        static_cast<unsigned>(gs.generation.v),
        gs.torn.text().c_str(),
        ps.arms.text().c_str(),
        ps.completions.text().c_str(),
        ps.chunks.text().c_str(),
        ps.coeff_words.text().c_str(),
        ps.parked.text().c_str(),
        ps.barrier_timeouts.text().c_str(),
        ps.errors.text().c_str(),
        ps.flt_flags.text().c_str(),
        ps.hdmi_int.text().c_str(),
        ps.gamma_cap.text().c_str(),
        ps.af_flags.text().c_str(),
        ps.afilter_skips.text().c_str(),
        ps.tail_fail.text().c_str(),
        static_cast<unsigned>(ps.step),
        app::video_i2c_outcome_name(vs.i2c),
        static_cast<unsigned>(vs.i2c_bus),
        vs.i2c_writes.text().c_str(),
        vs.i2c_errors.text().c_str(),
        static_cast<unsigned>(app::reg_for_print(vs.i2c_fail_reg).v),
        static_cast<unsigned>(vs.i2c_first_op),
        static_cast<unsigned>(app::reg_for_print(vs.i2c_first_reg).v),
        vs.i2c_first_errno.v,
        vs.i2c_last_errno.v,
        vs.i2c_verify_errors.text().c_str(),
        vs.i2c_poll_errors.text().c_str(),
        vs.i2c_reprobes.text().c_str(),
        vs.i2c_trips.text().c_str(),
        static_cast<unsigned>(vs.i2c_breaker_open),
        vs.spd_sends.text().c_str(),
        vs.spd_disables.text().c_str(),
        vs.spd_dv1_sends.text().c_str(),
        vs.spd_noname.text().c_str(),
        static_cast<unsigned>(app::reg_for_print(vs.spd_fail_reg).v),
        ips.rounds.text().c_str(),
        ips.events.text().c_str(),
        ips.keys_emitted.text().c_str(),
        ips.keys.keys_dropped.text().c_str(),
        ips.keys.key_sweeps.text().c_str(),
        ips.keys.keys_released.text().c_str(),
        ips.mouse_packets.text().c_str(),
        ips.kicks.text().c_str(),
        build_counts.rebuilds_done.text().c_str(),
        build_counts.rebuilds_refused.text().c_str(),
        ips.fd_evictions.text().c_str(),
        ips.enumerate_failures.text().c_str(),
        ips.rt_errors.text().c_str(),
        ips.devices.text().c_str(),
        ips.registered.text().c_str(),
        isc.mapped.text().c_str(),
        isc.slotted.text().c_str(),
        gate_word,
        isc.mask_recomputes.text().c_str(),
        ips.joy_seen.v,
        ips.joy_players.v,
        isc.axis_edges.text().c_str(),
        isc.mouse_remainder_bytes.text().c_str(),
        isc.key_overflows.text().c_str(),
        ips.keys.menu_keys.text().c_str(),
        ips.keys.menu_keys_dropped.text().c_str(),
        isc.quirk_drops.text().c_str(),
        ips.rejected.text().c_str(),
        0u,
        up.button_actions.text().c_str(),
        isc.live.text().c_str(),
        isc.ghost_slots.v,
        hash0.text().c_str(),
        hash1.text().c_str(),
        hash2.text().c_str(),
        hash3.text().c_str(),
        hash4.text().c_str(),
        hash5.text().c_str(),
        ms.file_items.text().c_str(),
        ms.abandoned.text().c_str(),
        ms.armed.text().c_str(),
        ms.publishes.text().c_str(),
        mgl_row0,
        dc.file_tx_count.text().c_str(),
        dc.file_tx_bytes.text().c_str(),
        static_cast<unsigned>(dc.file_tx_index.wire_word().low_byte()),
        dc.file_tx_window.text().c_str(),
        dc.file_tx_window_refusals.text().c_str(),
        static_cast<unsigned>(dc.file_tx_window_refusal_code),

        dc.blk_rounds.text().c_str(),
        dc.blk_served.text().c_str(),
        dc.blk_errors.text().c_str(),
        static_cast<unsigned>(dc.blk_err_code),
        dc.blk_oversize.text().c_str(),
        dc.blk_unencodable.text().c_str(),
        dc.blk_blank_filled.text().c_str(),
        dc.blk_write_failures.text().c_str(),
        dc.blk_stock.text().c_str(),
        dc.blk_config.text().c_str(),
        dc.blk_discarded.text().c_str(),
        dc.blk_deferred.text().c_str(),
        dc.blk_expired.text().c_str(),
        dc.blk_blocks.text().c_str(),
        dc.blk_pf_expired.text().c_str(),
        dc.blk_staging_expired.text().c_str(),
        dc.blk_stale.text().c_str(),

        db.declared.text().c_str(),
        db.bound.text().c_str(),
        db.refusals.text().c_str(),
        db.fallbacks.text().c_str(),
        db.retirements.text().c_str(),
        db.release_failures.text().c_str(),
        static_cast<unsigned>(ev_.online_cpus < 0 ? 0 : ev_.online_cpus),
        static_cast<unsigned>(ev_.cpu_coverage.applied),
        static_cast<unsigned long long>(rt_evidence_mask()),
        static_cast<unsigned long long>(fw::rt_evidence_expected(ev_)),
        rt_name_mask(),
        rt_first_errno(),

        rnd.epoch,
        epoch_ms_of(rnd).count(),
        rnd.steady.n,
        reactor::round_us(rnd.steady.min_ns),
        reactor::round_us(rnd.steady.max_ns),
        reactor::round_p99_us(rnd.steady),
        rnd.steady.over_1ms,
        static_cast<unsigned>(rnd.steady.max_blame.seg),
        static_cast<unsigned>(rnd.steady.max_blame.index.wire()),
        rnd.lifecycle.n,
        reactor::round_us(rnd.lifecycle.max_ns),
        reactor::round_p99_us(rnd.lifecycle),
        static_cast<unsigned>(rnd.lifecycle.max_blame.seg),
        static_cast<unsigned>(rnd.lifecycle.max_blame.index.wire()),
        static_cast<unsigned>(rnd.lifecycle.max_blame.lifecycle_marks.mask()),
        rnd.wake.n,
        reactor::round_avg_us(rnd.wake),
        reactor::round_us(rnd.wake.max_ns),
        reactor::round_p99_us(rnd.wake),
        rnd.tick_overruns,
        rnd.all_steady_rounds,
        reactor::round_us(rnd.all_steady_max_ns),
        static_cast<unsigned>(rnd.all_steady_blame.seg),
        static_cast<unsigned>(rnd.all_steady_blame.index.wire()),
        rnd.steady_max_epoch,
        rnd.all_steady_over_1ms,
        rnd.all_life_rounds,
        reactor::round_us(rnd.all_life_max_ns),
        static_cast<unsigned>(rnd.all_life_blame.seg),
        static_cast<unsigned>(rnd.all_life_blame.index.wire()),
        static_cast<unsigned>(rnd.all_life_blame.lifecycle_marks.mask()),
        reactor::round_us(rnd.all_wake_max_ns),
        cd.deadline_misses,
        cd.deadline_slots.mask(),
        cd.prefetch_state,
        cd.hits.text().c_str(),
        cd.misses.text().c_str(),
        cd.decodes.text().c_str(),
        cd.seeks.text().c_str(),
        cd.drops.text().c_str(),
        cd.errors.text().c_str(),
        dc.disc_sync_decompress.text().c_str(),
        dc.disc_park_timeouts.text().c_str(),
        dc.disc_prefetch_refusals.text().c_str(),

        dc.cd_flow_waits.text().c_str(),
        dc.cd_cdda_sectors.text().c_str(),

        dc.cd_data_sectors.text().c_str(),
        dc.cd_idle_ticks.text().c_str(),
        dc.cd_gated_ticks.text().c_str(),
        static_cast<unsigned>(dc.cd_drive_state),
        dc.cd_drive_track,
        static_cast<int>(dc.cd_drive_lba),
        static_cast<unsigned>(dc.cd_drive_is_data),
        static_cast<int>(dc.cd_drive_audio_lba),
        dc.cd_substitutes.text().c_str(),
        dc.cd_subcode_substitutes.text().c_str(),
        dc.cd_not_resident.text().c_str(),
        cd.decode_us,
        cd.evictions.text().c_str(),
        dc.cd_busy_ticks.text().c_str(),
        dc.cd_egress_abandons.text().c_str(),

        up.depth.text().c_str(),
        up.top_id.wire(),
        up.vis_publishes.text().c_str(),
        up.cell_refusals.text().c_str(),
        up.page_refusals.text().c_str(),
        up.button_levels.text().c_str(),
        up.button_edges.text().c_str(),
        up.button_longs.text().c_str(),
        up.button_injects.text().c_str(),
        up.button_core_resets.text().c_str(),
        up.last_hold_ms,
        fr.seq.v,
        shots_.drops(),
        shots_.result_drops(),
        shots_.written().text().c_str(),
        shots_.failed().text().c_str(),

        shot.captures.text().c_str(),
        shot.refused.text().c_str(),
        shot.torn.text().c_str(),
        diag_.drops(),
        diag_.truncations()
    );
}

}
