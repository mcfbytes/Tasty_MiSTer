// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_pump.h"

#include "app/input/input_gates_cell.h"
#include "infra/xthread/counter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <limits>
#include <memory>
#include <cerrno>
#include <ctime>
#include <utility>

#include "app/run_policy.h"
#include "infra/prelude.h"
#include "svc/config.h"
#include "svc/video/filter_store.h"
#include "hal/pixel_clock_mhz.h"
#include "svc/video/video_timing.h"

namespace mister::app {

namespace {

constexpr double kKhzPerMhz = 1000.0;

std::uint32_t fpix_detail(double f) noexcept {
    constexpr double kFpixHzCeiling = 4.0e9;
    if (!(f > 0.0) || !(f < kFpixHzCeiling))
        return 0u;
    return static_cast<std::uint32_t>(f);
}

std::uint32_t fpix_khz(double mhz) noexcept {
    constexpr double kFpixMhzCeiling = 4.0e6;
    constexpr double kRoundHalf = 0.5;
    if (!(mhz > 0.0) || !(mhz < kFpixMhzCeiling))
        return 0u;
    return static_cast<std::uint32_t>(mhz * kKhzPerMhz + kRoundHalf);
}

svc::IniScope::RefreshTenths refresh_tenths(const svc::video::VideoSample& s) noexcept {
    constexpr float kFabricHz = 100'000'000.f;
    constexpr double kTenthsPerHz = svc::IniScope::RefreshTenths::kPerHertz;
    constexpr double kMaxTenths = std::numeric_limits<std::uint16_t>::max();
    if (s.vtime == svc::video::FabricTicks::zero())
        return svc::IniScope::RefreshTenths{};
    const float hz = kFabricHz / static_cast<float>(s.vtime.count());
    const double tenths = std::min(std::round(static_cast<double>(hz) * kTenthsPerHz), kMaxTenths);
    return svc::IniScope::RefreshTenths{static_cast<std::uint16_t>(tenths)};
}

}

VideoPump::VideoPump(
    const svc::Vfs& vfs,
    const os::IClock& clock,
    const hal::VideoOutDecl& board,
    infra::OptRef<svc::video::adv7513::II2cAdapter> i2c,
    const hal::IHdmiInterrupt& hdmi_int,
    Wiring wiring
) noexcept
    : clock_(clock),
      output_(board.output.kind()),
      sends_filters_(hal::sends_scaler_filters(board)),
      fabric_tx_(hal::fabric_programs_transmitter(board)),
      pixel_pll_(wiring.pixel_pll),
      pixel_clock_cell_(wiring.pixel_clock),
      seat_(clock, board, i2c, hdmi_int),
      wire_(VideoWire::Wiring{.link_tx = wiring.link_tx, .replies = wiring.replies}),
      audio_(vfs, wire_, wiring.writes),
      composer_({wire_, audio_, clock_, wiring.cells.prelude, output_, sends_filters_}),
      filters_({.vfs = vfs, .wire = wire_, .composer = composer_, .writes = wiring.writes}),
      places_({.vfs = vfs, .wire = wire_, .composer = composer_, .writes = wiring.writes}),
      video_(
          std::in_place,
          svc::video::VideoService::Wiring{
              infra::OptRef<svc::video::VideoService::IVideoWireSink>{composer_},
              infra::OptRef<svc::video::VideoService::IResolutionSampler>{wire_},
              infra::OptRef<const hal::IPixelPll>{wiring.pixel_pll}
          },
          seat_.io()
      ),
      cells_(wiring.cells),
      activity_(wiring.activity),
      gates_cell_(wiring.gates),
      video_ini_cell_(wiring.video_ini),
      core_mode_cell_(wiring.core_mode),
      cec_(clock, cec_remote_),
      display_id_cell_(wiring.display_id) {

    video_->hdmi().set_hdmi_capable(false);

    if (output_ == hal::OutputKind::Fixed) {
        ini_force_.vsync = VsyncAdjust::Off;
        ini_.vsync_adjust = VsyncAdjust::Off;
    }
}

Adv7513Seat::Host VideoPump::seat_host() noexcept {
    return Adv7513Seat::Host{video_->hdmi(), composer_.answers()};
}

void VideoPump::on_frame_reply(const proto::LinkEvent::FrameReply& r) noexcept {

    if (composer_.owns(r.gen)) {
        composer_.on_reply(r);
    } else if (audio_.owns_runtime(r.gen)) {
        audio_.on_runtime_probe_reply(r.word, r.gen);
    }
}

void VideoPump::take_edge(const Adv7513Seat::Out& out) noexcept {
    if (out.error)
        last_error_ = out.error;
    if (out.outcome)
        stats_.i2c = *out.outcome;
    if (out.edge == Adv7513Seat::Edge::Lost)
        staged_.reset();
    if (out.edge == Adv7513Seat::Edge::Owed) {
        load_.pending = true;
        load_.edid_read = false;
    }
}

void VideoPump::take_mode(const Adv7513Seat::ModeOut& out) noexcept {
    if (out.error)
        last_error_ = out.error;
    if (out.outcome)
        note_i2c(*out.outcome);
}

VideoFilterDesk::LoadInputs VideoPump::filter_inputs(std::string_view core) const noexcept {
    svc::video::ScalerSeeds seeds{};
    seeds[svc::video::ScalerSlotIndex::of(svc::video::VFilter::Horz)] = ini_.vfilter_seeds.horz;
    seeds[svc::video::ScalerSlotIndex::of(svc::video::VFilter::Vert)] = ini_.vfilter_seeds.vert;
    seeds[svc::video::ScalerSlotIndex::of(svc::video::VFilter::Scanlines)] = ini_.vfilter_seeds
                                                                                 .scan;
    seeds[svc::video::ScalerSlotIndex::of(svc::video::VFilter::Ilace)] = ini_.vfilter_seeds.ilace;
    return VideoFilterDesk::LoadInputs{
        .core = core,
        .seeds = seeds,
        .preset_default = ini_.preset_default,
        .shmask_default = ini_.shmask_default,
        .shmask_mode_default = ini_.shmask_mode_default,
        .direct_video = ini_.direct_video_asked
    };
}

void VideoPump::load_filters() {

    std::unique_ptr<svc::video::FilterSet> set = filters_.load(filter_inputs(core_name_.view()));
    scaling_.set_filter_mode(filters_.filter_mode());
    composer_.take_filters(std::move(set));
    stats_.filter_loads.add();
    publish_scaling_policy();
}

void VideoPump::reseed_filters() {
    if (!sends_filters_ || !filters_.available())
        return;
    filters_.reseed(filter_inputs(core_name_.view()));
}

void VideoPump::latch_spec(std::string_view spec) noexcept {
    (void)spec_.assign(spec);
}

void VideoPump::apply_run_policy(const RunPolicy& policy) noexcept {
    if (policy.force_vsync) {
        VsyncAdjust v = *policy.force_vsync;
        if (v == VsyncAdjust::LowLag || output_ == hal::OutputKind::Fixed)
            v = VsyncAdjust::Off;
        ini_force_.vsync = v;
        ini_.vsync_adjust = v;
    }
    if (policy.replay_ini) {
        ini_force_.replay = true;
        ini_force_.strict_direct_video = *policy.replay_ini;
    }
}

void VideoPump::set_mode_override(std::string_view spec) noexcept {
    latch_spec(spec);
    override_latched_ = true;
}

bool VideoPump::hdmi_sink_detached() const noexcept {
    TASTY_SEAT_BODY(VideoPump);
    return video_->hdmi().sink_detached();
}

bool VideoPump::take_fb_cmd(std::string_view) noexcept {
    TASTY_SEAT_BODY(VideoPump);
    const PublishOnExit publish_on_exit{this};
    stats_.fb_cmds_dropped.add();
    return true;
}

bool VideoPump::take_video_mode(std::string_view spec) noexcept {
    TASTY_SEAT_BODY(VideoPump);
    const PublishOnExit publish_on_exit{this};
    if (spec.empty()) {
        stats_.empty_specs.add();
        return true;
    }

    set_mode_override(spec);
    stats_.routed.add();
    load_.pending = true;
    return true;
}

void VideoPump::on_core_loaded(const VideoLoadIdentity& id, bool front_end) {
    set_core_name(id.core);
    set_spd_identity(id.spd.view(), id.rotation);
    set_home_name(id.home);
    arm_load_edge(id, front_end);
}

void VideoPump::arm_load_edge(const VideoLoadIdentity& id, bool front_end) {
    const PublishOnExit publish_on_exit{this};
    i2c_held_ = false;
    staged_.reset();
    stats_.edges.add();

    load_ = LoadEdge{};
    load_.pending = true;
    load_.filters_pending = true;
    load_.front_end = front_end;
    load_.may_show_framebuffer = id.shows_own_framebuffer;
    load_.geo_gen_seen = video_->resolution_generation();
    if (pixel_clock_cell_)
        load_.clock = pixel_clock_cell_->sample().value;
    if (load_.clock_fixed())
        stats_.clock_fixed_loads.add();
    scaling_.on_load_edge();
    composer_.arm(front_end);
    filters_.on_load_edge();
    places_.on_load_edge(id.places_picture);
    seat_.on_core_loaded(seat_host());
    video_->reset_resolution_gate();
    publish_scaling_policy();
}

void VideoPump::on_session_over() {
    const PublishOnExit publish_on_exit{this};
    composer_.abandon();
    filters_.abandon();
    places_.abandon();
    if (load_.pending) {
        load_.pending = false;
        load_.filters_pending = false;
        stats_.abandoned.add();
    }
}

void VideoPump::serve() noexcept {
    TASTY_SEAT_BODY(VideoPump);
    const PublishOnExit publish_on_exit{this};

    if (i2c_held_)
        return;
    service_recovery();
    service_mode_phase();

    geo_polls_.add();
    if (const auto r = video_->poll_resolution(); !r) {
        if (r.error().code != Errc::not_found)
            last_error_ = r.error();
    }
    const auto g = video_->resolution_generation();
    if (g != load_.geo_gen_seen) {
        load_.geo_gen_seen = g;
        load_.geo_edges.add();
        places_.on_geometry_edge();
        publish_core_mode();
        compose_yc();
        const bool moved = move_core_framebuffer_();
        if (!moved)
            service_family_switch();
        scaling_.note_overflow(video_->info().picture());

        if (!moved
            && (spd_form_ == svc::video::SpdForm::Dv1
                || spd_form_ == svc::video::SpdForm::Dv1Menu)) {
            resend_spd_();
        }
    }
    follow_video_ini();

    if (!load_.pending && load_.vrr.take_reapply())
        reapply_live();
    take_edge(seat_.hotplug(seat_host(), init_options()));
    service_cec();
    service_idle_blank();
    composer_.service();

    if (filters_.available() && filters_.filter_mode() != scaling_.filter_mode()) {
        scaling_.set_filter_mode(filters_.filter_mode());
        publish_scaling_policy();
    }
    filters_.service();
    service_place();
    service_scaler_caps();
    audio_.tick(clock_.now());

    if (!load_.pending)
        return;
    load_.pending = false;
    if (const auto r = apply_now(); !r)
        last_error_ = r.error();
}

void VideoPump::publish_monitoring() noexcept {
    Adv7513Seat::apply(seat_.report(), stats_);
    stats_.i2c_bus = seat_.probe().bus.value_or(kI2cBusNeverAcked);
    cells_.stats.publish(stats_);

    GeometryRecord g{};
    const svc::video::VideoSample& s = video_->info();
    g.valid = load_.geo_edges != infra::Tally{} || !s.res.empty() || s.active.width != 0u;
    g.fb_en = s.fb_en();
    g.rotated = s.rotated();
    g.res = s.res;
    g.width = s.active.width;
    g.height = s.active.height;
    g.rate = FrameTicks::plausible(s.vtime);
    g.core_seq = wire_.sampled_core_seq();
    cells_.geometry.publish(g);
}

VideoModes VideoPump::video_modes() const noexcept {
    TASTY_SEAT_BODY(VideoPump);
    const svc::video::VideoSample& s = video_->info();
    const svc::Resolution fb{.width = s.fb_width, .height = s.fb_height};
    return VideoModes{
        .core = s.fb_en() ? fb : s.active,
        .interlaced = s.interlaced(),
        .line = svc::video::FabricTicks{s.htime},
        .frame = s.vtime,
        .output = scaling_.named_size(),
        .clock = hal::PixelClockMhz::of(stats_.last_fpix_khz / kKhzPerMhz),
        .output_frame = s.vtimeh
    };
}

void VideoPump::publish_scaling_policy() noexcept {
    svc::video::ScalingPolicy policy = scaling_.policy(load_.front_end);
    policy.place = place_sent_ = places_.poll();
    policy.fb_par_every_pass = load_.may_show_framebuffer && ini_.direct_video_asked;
    policy.direct_video_held_off = load_.core_framebuffer;
    wire_.publish_policy(policy);
}

void VideoPump::service_place() {
    if (places_.poll() != place_sent_)
        publish_scaling_policy();
    places_.service();
}

void VideoPump::service_scaler_caps() {
    if (output_ == hal::OutputKind::Fixed)
        return;
    const ScalingDesk::CapsMove moved = scaling_.take_caps(composer_.scaler_caps());
    if (moved == ScalingDesk::CapsMove::None)
        return;
    publish_scaling_policy();

    if (moved == ScalingDesk::CapsMove::Downscale)
        composer_.owe_scaling_pair();
}

void VideoPump::service_idle_blank() {

    if (const auto g = gates_reader_.take_if_changed(gates_cell_))
        gates_ = *g;
    const auto want = idle_.tick(clock_.now(), activity_.get(), gates_.grabbed);
    if (!want.has_value())
        return;

    const auto bus = seat_.bus();
    if (!bus)
        return;
    if (auto r = video_->hdmi().request_power(*bus, *want); !r)
        last_error_ = r.error();
}

void VideoPump::service_recovery() {
    if (i2c_held_)
        return;
    take_edge(seat_.recover());
}

void VideoPump::set_core_name(std::string_view name) noexcept {
    (void)core_name_.assign(name);
}

void VideoPump::set_home_name(std::string_view name) noexcept {
    (void)home_name_.assign(name);
}

void VideoPump::set_spd_identity(std::string_view name, proto::RotationDir dir) noexcept {
    (void)spd_name_.assign(name);
    spd_dir_ = dir;
}

void VideoPump::note_menu_present(bool present) noexcept {
    if (present == menu_present_)
        return;
    menu_present_ = present;
    if (spd_form_ != svc::video::SpdForm::Dv1Menu)
        return;

    if (i2c_held_)
        return;
    const PublishOnExit publish_on_exit{this};
    resend_spd_();
}

Adv7513Seat::Spd VideoPump::spd_inputs() const noexcept {

    const proto::RotationDir dir = load_.core_framebuffer ? proto::RotationDir::None : spd_dir_;
    return Adv7513Seat::Spd{spd_name_.view(), spd_form_, dir, menu_present_};
}

std::optional<svc::video::VideoSample> VideoPump::spd_sample_() const {
    if (!load_.core_framebuffer)
        return video_->info();
    if (!load_.programmed)
        return std::nullopt;
    return svc::video::output_spd_sample(*load_.programmed);
}

void VideoPump::resend_spd_() {
    if (const auto sample = spd_sample_())
        take_edge(seat_.update_spd(spd_inputs(), *sample));
}

void VideoPump::note_i2c(I2cOutcome o) noexcept {
    if (!seat_.init_ok() && stats_.i2c == I2cOutcome::Failed && o != I2cOutcome::Failed) {
        return;
    }
    stats_.i2c = o;
}

void VideoPump::service_mode_phase() {
    if (!staged_)
        return;

    if (composer_.holding_mode()) {
        staged_->at = clock_.now();
        return;
    }

    if (composer_.mode_edge() == PreludeComposer::ModeEdge::Emitted) {
        const svc::video::Modeline mode = staged_->mode;
        staged_.reset();
        take_mode(seat_.program_mode(mode));
        send_vrr(mode);
        return;
    }

    if (clock_.now() - staged_->at < std::chrono::milliseconds{kModeSettleMs})
        return;

    staged_.reset();
    note_i2c(I2cOutcome::Noemit);
}

void VideoPump::load_spec_from_ini() {
    load_.ini_read = true;
    stats_.ini_reads.add();

    video_ini_reader_.forget();
    const bool taken = video_ini_reader_.take_if_changed(video_ini_cell_, video_ini_body_);

    if (!taken && video_ini_cell_.generation().held())
        return;
    project_video_ini();
}

void VideoPump::project_video_ini() {
    const svc::ConfigSnapshot& in_force = video_ini_body_.cfg;
    VideoIni::Force force = ini_force_;
    force.core_framebuffer = load_.core_framebuffer;
    ini_ = parse_video_ini(in_force, force);
    scaling_.set_vscale(ini_.vscale_mode, ini_.vscale_border);
    afilter_default_ = in_force.afilter_default();
    idle_.set_timeout_minutes(in_force.hdmi_off());
    if (fabric_tx_ && in_force.hdmi_off() != std::chrono::minutes::zero() && !hdmi_off_noted_) {
        hdmi_off_noted_ = true;
        std::fprintf(
            stderr,
            "mister: video: hdmi_off is not honoured: the fabric owns the HDMI "
            "transmitter, so no power pin is written\n"
        );
    }

    if (override_latched_)
        return;
    latch_spec(in_force.video_mode());
}

void VideoPump::follow_video_ini() {
    if (!load_.ini_read || load_.pending)
        return;
    if (!video_ini_reader_.unread(video_ini_cell_))
        return;
    const VideoIni before = ini_;
    const std::string spec_before{spec_.view()};
    if (!video_ini_reader_.take_if_changed(video_ini_cell_, video_ini_body_))
        return;
    stats_.ini_reads.add();
    project_video_ini();
    if (!before.same_filter_defaults(ini_))
        reseed_filters();
    if (!before.same_followers(ini_))
        send_picture();
    publish_scaling_policy();

    if (move_core_framebuffer_())
        return;
    if (before.same_output(ini_) && spec_before == spec_.view())
        return;
    reapply_live();
}

void VideoPump::reapply_live() {
    const svc::video::SpdForm form = svc::video::spd_form(ini_.direct_video_asked, ini_.spd_quirk);
    if (form != spd_form_) {
        spd_form_ = form;
        resend_spd_();
    }
    if (output_ == hal::OutputKind::Fixed)
        return;
    const ModeResolver::Families& fams = resolve_families();

    if (load_.geo_edges != infra::Tally{}
        && !load_.front_end
        && !load_.clock_fixed()
        && !load_.core_framebuffer
        && (ini_.vsync_adjust != VsyncAdjust::Off
            || svc::video::video_timing::adjusts_resolution(scaling_.vscale_mode()))) {
        service_family_switch();
        return;
    }
    if (const auto r = apply_family(fams.of(svc::video::VmodeFamily::Default), 0.0); !r) {
        last_error_ = r.error();
    }
}

svc::video::adv7513::InitOptions VideoPump::init_options() const noexcept {
    svc::video::adv7513::InitOptions o = ini_.init;
    if (load_.edid_dvi)
        o.dvi_mode = true;
    return o;
}

void VideoPump::publish_core_mode() noexcept {
    if (load_.front_end)
        return;
    const svc::video::VideoSample& s = video_->info();
    const auto mode = svc::IniScope::VideoMode::at(s.active, refresh_tenths(s));
    if (load_.core_mode_sent && *load_.core_mode_sent == mode)
        return;
    load_.core_mode_sent = mode;
    core_mode_cell_.publish(mode);
}

Ex<void> VideoPump::apply_now() {
    if (!load_.ini_read)
        load_spec_from_ini();

    composer_.begin(
        PreludeComposer::Inputs{
            .ar_custom = ar_custom_words(ini_.ar_cust),
            .shadow = svc::video::ShadowMaskWord{0x0000},
            .core = core_name_.view(),
            .afilter_default = afilter_default_
        }
    );
    if (load_.filters_pending) {
        load_.filters_pending = false;

        if (sends_filters_)
            load_filters();
        places_.load(
            {.core = core_name_.view(),
             .home = home_name_.view(),
             .shared_folder = video_ini_body_.cfg.shared_folder()}
        );
    }

    spd_form_ = svc::video::spd_form(ini_.direct_video_asked, ini_.spd_quirk);

    const bool moved = std::exchange(load_.framebuffer_moved, false);
    const std::optional<svc::video::VideoSample> picture = spd_sample_();
    Adv7513Seat::Spd spd = spd_inputs();
    if (moved || !picture)
        spd.form = svc::video::SpdForm::None;

    take_edge(seat_.configure(seat_host(), init_options(), spd, picture.value_or(video_->info())));
    send_picture();

    if (display_id_cell_)
        ensure_edid_read();

    const Ex<void> applied = output_ == hal::OutputKind::Fixed
        ? Ex<void>{}
        : apply_family(resolve_families().of(svc::video::VmodeFamily::Default), 0.0);
    if (moved) {
        if (applied) {
            resend_spd_();

            composer_.owe_scaling_pair();
        }
        video_->request_force_sample();
    }
    return applied;
}

bool VideoPump::move_core_framebuffer_() {
    const svc::video::VideoSample& s = video_->info();
    const bool showing = load_.may_show_framebuffer
        && ini_.direct_video_asked
        && (s.hps_fb() ? load_.core_framebuffer : s.fb_en());
    if (showing == load_.core_framebuffer)
        return false;
    load_.core_framebuffer = showing;
    load_.framebuffer_moved = true;
    load_.pending = true;
    project_video_ini();
    seat_.owe_init();
    publish_scaling_policy();
    return true;
}

const ModeResolver::Families& VideoPump::resolve_families() {
    ModeResolver::Facts facts{
        .spec = spec_.view(),
        .ini = ini_,
        .video = *video_,
        .support_fhd = support_fhd_,
        .clock = load_.clock
    };
    if (ModeResolver::reads_edid(facts)) {

        ensure_edid_read();
        facts.edid = video_->hdmi().edid().full();
    }
    const ModeResolver::Resolved r = ModeResolver::resolve(facts);
    load_.edid_dvi = r.edid_dvi;
    if (r.default_fell_back)
        stats_.parse_fallbacks.add();
    if (r.edid_preferred) {
        std::fprintf(
            stderr,
            "mister: video: EDID preferred mode %ux%u, %.3f MHz%s\n",
            r.edid_preferred->h.active,
            r.edid_preferred->v.active,
            r.edid_preferred->fpix_mhz,
            load_.edid_dvi ? ", DVI" : ""
        );
    }
    load_.families = r.families;
    return *load_.families;
}

void VideoPump::service_family_switch() {
    namespace vt = svc::video::video_timing;
    if (!load_.families
        || load_.front_end
        || output_ == hal::OutputKind::Fixed
        || load_.clock_fixed()
        || load_.core_framebuffer)
        return;
    const ModeResolver::Families& fams = *load_.families;
    const bool by_resolution = vt::adjusts_resolution(scaling_.vscale_mode());
    if (ini_.vsync_adjust == VsyncAdjust::Off && !by_resolution) {
        service_fabric_vrr(fams);
        return;
    }
    const svc::video::VideoSample& s = video_->info();
    const svc::video::FabricTicks vtime = s.vtime;
    const vt::RefreshBand band{.min_hz = ini_.refresh_min, .max_hz = ini_.refresh_max};
    const auto choice = vt::select_family(
        vtime,
        {.switching = ini_.vsync_adjust != VsyncAdjust::Off,
         .have_pal = fams.of(svc::video::VmodeFamily::Pal).configured,
         .have_ntsc = fams.of(svc::video::VmodeFamily::Ntsc).configured}
    );
    ModeShape shape{.mode = fams.of(choice.family).stored.mode};

    if (by_resolution) {
        if (auto adjusted = vt::resolution_adjust(
                shape.mode,
                s,
                scaling_.vscale_mode(),
                video_->supports_pr()
            )) {
            shape.mode = *adjusted;
            shape.reshaped = true;
        }
    }
    if (choice.adjustable) {

        const auto lock = ini_.scanrate_lock ? vt::lock_scanrate(shape.mode, vtime)
                                             : std::optional<vt::ScanrateLock>{};
        ModeShape held = shape;
        if (lock) {
            held.mode.v.front_porch = lock->vfp;
            held.mode.v.back_porch = lock->vbp;
            held.reshaped = true;
        }

        if (const auto est = vt::estimate_fpix(held.mode, vtime, band)) {
            shape = held;
            const auto exact = hal::PixelClockMhz::of(*est);
            shape.fpix_mhz = lock && exact ? held_scanrate_clock(shape.mode, *exact).mhz() : *est;

            if (!lock && ini_.vsync_adjust == VsyncAdjust::LowLag)
                shape = with_trim_room_(shape, vtime);
        }

        shape.keep_buffered = ini_.scanrate_lock
            && vt::rotation_needs_buffered_scaler(shape.mode, std::nullopt, s);
    }
    stats_.family_switches.add();
    if (const auto r = apply_shaped(fams.of(choice.family), shape); !r) {
        last_error_ = r.error();
        return;
    }

    video_->request_force_sample();
}

hal::PixelClockMhz VideoPump::held_scanrate_clock(
    const svc::video::Modeline& mode,
    hal::PixelClockMhz exact
) const noexcept {
    const auto table = hal::PixelClockMhz::of(mode.fpix_mhz);
    if (!table)
        return exact;
    return pixel_pll_.held_scanrate_clock({.table = *table, .exact = exact});
}

VideoPump::ModeShape VideoPump::with_trim_room_(
    const ModeShape& shape,
    svc::video::FabricTicks vtime
) const {
    const auto wanted = hal::PixelClockMhz::of(shape.fpix_mhz);
    if (!wanted || pixel_pll_.trim_room(*wanted) != hal::TrimRoom::WholeMultiplier)
        return shape;
    const auto padded = svc::video::video_timing::pad_for_trim(shape.mode, vtime, pixel_pll_);
    if (!padded)
        return shape;
    ModeShape out = shape;
    out.mode = padded->mode;
    out.fpix_mhz = padded->clock.mhz();
    out.reshaped = true;
    return out;
}

Ex<void> VideoPump::apply_family(const FamilyMode& fm, double fpix_mhz) {
    return apply_shaped(fm, ModeShape{.mode = fm.stored.mode, .fpix_mhz = fpix_mhz});
}

Ex<void> VideoPump::apply_shaped(const FamilyMode& fm, const ModeShape& shape) {

    const bool vrr = !load_.clock_fixed() && plan_vrr_for_apply();
    svc::video::Modeline m = vrr ? load_.vrr.stretch(shape.mode) : shape.mode;
    const double fpix_mhz = vrr ? m.fpix_mhz : shape.fpix_mhz;
    const bool adjusted = fpix_mhz > 0.0;
    const double clock = adjusted ? fpix_mhz : shape.mode.fpix_mhz;

    stats_.last_mode_index = fm.index;
    stats_.last_fpix_khz = fpix_khz(clock);

    svc::video::PllBlock pll_block{};
    if (fm.have_raw_pll && !adjusted && !shape.reshaped) {
        pll_block = fm.raw_pll;
    } else {
        const auto target = hal::PixelClockMhz::of(clock);
        if (!target) {
            stats_.solve_failures.add();
            return std::unexpected(Error{Errc::bad_format, ERR_SITE(), fpix_detail(clock)});
        }

        const auto plan = pixel_pll_.plan(*target);
        if (!plan) {
            stats_.zero_divider.add();
            return std::unexpected(Error{Errc::bad_format, ERR_SITE(), fpix_detail(clock)});
        }
        if (plan->approximated)
            stats_.approximated.add();

        if (!adjusted)
            pll_block = plan->block;
    }

    m.fpix_mhz = fpix_mhz;
    svc::video::Modeline::WireOptions wire = ini_.wire;
    wire.use_vrr = vrr;
    if (shape.keep_buffered || load_.clock_fixed())
        wire.vsync_align = false;
    const auto r = video_->apply(m, pll_block, wire);
    if (!r) {
        stats_.stage_failures.add();
        return r;
    }
    stats_.applies.add();
    load_.programmed = shape.mode;
    load_.vrr.note_applied(vrr);
    output_lock_ = ini_.vsync_adjust == VsyncAdjust::LowLag && shape.fpix_mhz > 0.0
        ? OutputLock::Locked
        : OutputLock::Free;
    last_apply_ = clock_.now();

    if (seat_.attached() && seat_.init_ok()) {
        staged_ = StagedMode{.mode = shape.mode, .at = *last_apply_};
    } else {
        staged_.reset();
    }
    scaling_.on_apply(shape.mode);
    filters_.on_output_height(scaling_.output_lines());
    publish_scaling_policy();
    return {};
}

}
