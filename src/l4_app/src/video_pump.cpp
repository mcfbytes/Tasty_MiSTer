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
#include <span>
#include <utility>
#include <variant>

#include "app/run_policy.h"
#include "hal/fact_field.h"
#include "infra/prelude.h"
#include "svc/config.h"
#include "svc/video/edid_mode.h"
#include "svc/video/filter_store.h"
#include "hal/pixel_clock_mhz.h"
#include "svc/video/video_timing.h"
#include "svc/video/vrr.h"

namespace mister::app {

namespace {

std::uint32_t fpix_detail(double f) noexcept {
    constexpr double kFpixHzCeiling = 4.0e9;
    if (!(f > 0.0) || !(f < kFpixHzCeiling))
        return 0u;
    return static_cast<std::uint32_t>(f);
}

std::uint32_t fpix_khz(double mhz) noexcept {
    constexpr double kFpixMhzCeiling = 4.0e6;
    constexpr double kKhzPerMhz = 1000.0;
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

bool fabric_owns_transmitter(const hal::VideoOutDecl& board) noexcept {
    const auto reach = board.transmitter.resolve(
        ERR_SITE(),
        hal::fact_ordinal(hal::FactField::VideoTransmitter)
    );
    return reach && !reach->buses();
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
      fabric_tx_(fabric_owns_transmitter(board)),
      pixel_pll_(wiring.pixel_pll),
      seat_(clock, board, i2c, hdmi_int),
      wire_(VideoWire::Wiring{.link_tx = wiring.link_tx, .replies = wiring.replies}),
      audio_(vfs, wire_, wiring.writes),
      composer_({wire_, audio_, clock_, output_, sends_filters_}),
      filters_({.vfs = vfs, .wire = wire_, .composer = composer_, .writes = wiring.writes}),
      video_(
          std::in_place,
          svc::video::VideoService::Wiring{
              infra::OptRef<svc::video::VideoService::IVideoWireSink>{composer_},
              infra::OptRef<svc::video::VideoService::IResolutionSampler>{wire_},
              infra::OptRef<const hal::IPixelPll>{wiring.pixel_pll}
          },
          seat_.io()
      ),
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
    return Adv7513Seat::Host{video_->hdmi(), composer_.answers(), stats_, last_error_};
}

void VideoPump::on_frame_reply(const proto::LinkEvent::FrameReply& r) noexcept {

    if (composer_.owns(r.gen)) {
        composer_.on_reply(r);
    } else if (audio_.owns_runtime(r.gen)) {
        audio_.on_runtime_probe_reply(r.word, r.gen);
    }
}

void VideoPump::take_edge(Adv7513Seat::Edge e) noexcept {
    if (e == Adv7513Seat::Edge::Lost)
        mode_pending_ = false;
    if (e == Adv7513Seat::Edge::Owed) {
        pending_ = true;
        edid_read_ = false;
    }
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
        .direct_video = ini_.direct_video
    };
}

void VideoPump::load_filters() {

    const auto core = svc::CoreSlug::of(core_name_.view());
    if (!core)
        fatal(Error{Errc::bad_format, ERR_SITE(), 0}, "core name is not a slug");
    std::unique_ptr<svc::video::FilterSet> set = filters_.load(filter_inputs(core->view()));
    filter_mode_ = filters_.filter_mode();
    composer_.take_filters(std::move(set));
    ++stats_.filter_loads;
    publish_scaling_policy();
}

void VideoPump::reseed_filters() {
    if (!sends_filters_ || !filters_.available())
        return;
    const auto core = svc::CoreSlug::of(core_name_.view());
    if (!core)
        return;
    filters_.reseed(filter_inputs(core->view()));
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
    ++stats_.fb_cmds_dropped;
    return true;
}

bool VideoPump::take_video_mode(std::string_view spec) noexcept {
    TASTY_SEAT_BODY(VideoPump);
    const PublishOnExit publish_on_exit{this};
    if (spec.empty()) {
        ++stats_.empty_specs;
        return true;
    }

    set_mode_override(spec);
    ++stats_.routed;
    pending_ = true;
    return true;
}

void VideoPump::on_core_loaded(const VideoLoadIdentity& id, bool front_end) {
    set_core_name(id.core);
    set_spd_identity(id.home, id.rotation);
    arm_load_edge(front_end);
}

void VideoPump::arm_load_edge(bool front_end) {
    const PublishOnExit publish_on_exit{this};
    i2c_held_ = false;
    ++stats_.edges;
    pending_ = true;
    ini_read_ = false;

    filters_pending_ = true;
    filter_mode_ = svc::video::ScalerSlotMode::off();

    families_valid_ = false;

    front_end_ = front_end;
    edid_read_ = false;
    edid_dvi_ = false;
    edid_full_hd_ = false;
    core_mode_sent_.reset();
    composer_.arm(front_end_);
    filters_.on_load_edge();
    seat_.on_core_loaded(seat_host());
    video_->reset_resolution_gate();
    geo_edges_ = 0;
    geo_gen_seen_ = video_->resolution_generation();
    scaler_caps_ = svc::ScalerCaps{};
    overflow_seen_ = svc::Resolution{};
    vrr_plan_ = svc::video::VrrPlan{};
    vrr_bit_sent_ = false;
    vrr_reapply_owed_ = false;
    publish_scaling_policy();
}

void VideoPump::on_session_over() {
    const PublishOnExit publish_on_exit{this};
    composer_.abandon();
    filters_.abandon();
    if (pending_) {
        pending_ = false;
        filters_pending_ = false;
        ++stats_.abandoned;
    }
}

void VideoPump::serve() noexcept {
    TASTY_SEAT_BODY(VideoPump);
    const PublishOnExit publish_on_exit{this};

    if (i2c_held_)
        return;
    service_recovery();
    service_mode_phase();

    ++geo_polls_;
    if (const auto r = video_->poll_resolution(); !r) {
        if (r.error().code != Errc::not_found)
            last_error_ = r.error();
    }
    const auto g = video_->resolution_generation();
    if (g != geo_gen_seen_) {
        geo_gen_seen_ = g;
        ++geo_edges_;
        publish_core_mode();
        compose_yc();
        service_family_switch();
        note_downscale_overflow();

        if (spd_form_ == svc::video::SpdForm::Dv1 || spd_form_ == svc::video::SpdForm::Dv1Menu) {
            seat_.update_spd(seat_host(), spd_inputs(), video_->info());
        }
    }
    follow_video_ini();

    if (vrr_reapply_owed_ && !pending_) {
        vrr_reapply_owed_ = false;
        reapply_live();
    }
    take_edge(seat_.hotplug(seat_host(), init_options()));
    service_cec();
    service_idle_blank();
    composer_.service();

    if (filters_.available() && filters_.filter_mode() != filter_mode_) {
        filter_mode_ = filters_.filter_mode();
        publish_scaling_policy();
    }
    filters_.service();
    service_scaler_caps();
    audio_.tick(clock_.now());

    if (!pending_)
        return;
    pending_ = false;
    if (const auto r = apply_now(); !r)
        last_error_ = r.error();
}

void VideoPump::publish_monitoring() noexcept {
    Adv7513Seat::apply(seat_.report(), stats_);
    stats_cell_.publish(stats_);

    GeometryRecord g{};
    const svc::video::VideoSample& s = video_->info();
    g.valid = geo_edges_ != 0u || !s.res.empty() || s.active.width != 0u;
    g.fb_en = s.fb_en();
    g.rotated = s.rotated();
    g.res = s.res;
    g.width = s.active.width;
    g.height = s.active.height;
    g.rate = FrameTicks::plausible(s.vtime);
    g.core_seq = wire_.sampled_core_seq();
    geo_cell_.publish(g);
}

void VideoPump::publish_scaling_policy() noexcept {
    svc::video::ScalingPolicy p{};
    p.scrw = scrw_;
    p.scrh = scrh_;
    p.vscale_mode = vscale_mode_;
    p.vscale_border = vscale_border_;
    p.yc = yc_;
    p.filter_mode = filter_mode_;
    p.front_end = front_end_;
    p.scaler = scaler_caps_;
    wire_.publish_policy(p);
}

void VideoPump::service_scaler_caps() {
    if (output_ == hal::OutputKind::Fixed)
        return;
    const auto caps = composer_.scaler_caps();
    if (!caps || caps->same_features(scaler_caps_))
        return;
    const bool reshaped = caps->downscale() != scaler_caps_.downscale();
    scaler_caps_ = *caps;
    if (!scaler_caps_.downscale()) {
        std::fprintf(
            stderr,
            "mister: scaler: no downscale path (0x20 reply %s): the HDMI window is held at "
            "or above the core's picture\n",
            scaler_caps_.word().text().c_str()
        );
    }
    if (!scaler_caps_.vga_scaler()) {
        std::fprintf(
            stderr,
            "mister: scaler: no scaled analog output (0x20 reply %s): vga_scaler is "
            "ignored, the analog output shows the core's own picture\n",
            scaler_caps_.word().text().c_str()
        );
    }
    publish_scaling_policy();

    if (reshaped)
        composer_.owe_scaling_pair();
}

void VideoPump::note_downscale_overflow() {
    if (scaler_caps_.downscale() || scrw_ == 0 || scrh_ == 0)
        return;
    const svc::Resolution pic = video_->info().picture();
    const svc::Resolution frame{.width = scrw_, .height = scrh_};
    if (pic.width <= frame.width && pic.height <= frame.height)
        return;
    if (pic == overflow_seen_)
        return;
    overflow_seen_ = pic;
    std::fprintf(
        stderr,
        "mister: scaler: the core's %ux%u picture exceeds the %ux%u HDMI frame and this "
        "core has no downscale path; set a video_mode of at least %ux%u\n",
        pic.width,
        pic.height,
        frame.width,
        frame.height,
        pic.width,
        pic.height
    );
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
    take_edge(seat_.recover(seat_host()));
}

void VideoPump::set_core_name(std::string_view name) noexcept {
    (void)core_name_.assign(name);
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
    seat_.update_spd(seat_host(), spd_inputs(), video_->info());
}

Adv7513Seat::Spd VideoPump::spd_inputs() const noexcept {
    return Adv7513Seat::Spd{spd_name_.view(), spd_form_, spd_dir_, menu_present_};
}

void VideoPump::note_i2c(I2cOutcome o) noexcept {
    if (!seat_.init_ok() && stats_.i2c == I2cOutcome::Failed && o != I2cOutcome::Failed) {
        return;
    }
    stats_.i2c = o;
}

void VideoPump::service_mode_phase() {
    if (!mode_pending_)
        return;

    if (composer_.holding_mode()) {
        stage_at_ = clock_.now();
        return;
    }

    if (composer_.mode_edge() == PreludeComposer::ModeEdge::Emitted) {
        mode_pending_ = false;
        if (const auto o = seat_.program_mode(seat_host(), pending_mode_))
            note_i2c(*o);
        send_vrr(pending_mode_);
        return;
    }

    if (clock_.now() - stage_at_ < std::chrono::milliseconds{kModeSettleMs})
        return;

    mode_pending_ = false;
    note_i2c(I2cOutcome::Noemit);
}

void VideoPump::load_spec_from_ini() {
    ini_read_ = true;
    ++stats_.ini_reads;

    video_ini_reader_.forget();
    const bool taken = video_ini_reader_.take_if_changed(video_ini_cell_, video_ini_body_);

    if (!taken && video_ini_cell_.generation().held())
        return;
    project_video_ini();
}

void VideoPump::project_video_ini() {
    const svc::ConfigSnapshot& in_force = video_ini_body_.cfg;
    ini_ = parse_video_ini(in_force, ini_force_);
    vscale_mode_ = ini_.vscale_mode;
    vscale_border_ = ini_.vscale_border;
    afilter_default_ = in_force.values().afilter_default;
    idle_.set_timeout_minutes(std::chrono::minutes{in_force.values().hdmi_off});
    if (fabric_tx_ && in_force.values().hdmi_off != 0 && !hdmi_off_noted_) {
        hdmi_off_noted_ = true;
        std::fprintf(
            stderr,
            "mister: video: hdmi_off is not honoured: the fabric owns the HDMI "
            "transmitter, so no power pin is written\n"
        );
    }

    if (override_latched_)
        return;
    latch_spec(std::string_view{in_force.values().video_mode});
}

void VideoPump::follow_video_ini() {
    if (!ini_read_ || pending_)
        return;
    if (!video_ini_reader_.unread(video_ini_cell_))
        return;
    const VideoIni before = ini_;
    const std::string spec_before{spec_.view()};
    if (!video_ini_reader_.take_if_changed(video_ini_cell_, video_ini_body_))
        return;
    ++stats_.ini_reads;
    project_video_ini();
    if (!before.same_filter_defaults(ini_))
        reseed_filters();
    if (!before.same_followers(ini_))
        send_picture();
    publish_scaling_policy();
    if (before.same_output(ini_) && spec_before == spec_.view())
        return;
    reapply_live();
}

void VideoPump::reapply_live() {
    const svc::video::SpdForm form = svc::video::spd_form(ini_.direct_video, ini_.spd_quirk);
    if (form != spd_form_) {
        spd_form_ = form;
        seat_.update_spd(seat_host(), spd_inputs(), video_->info());
    }
    if (output_ == hal::OutputKind::Fixed)
        return;
    resolve_families();

    if (geo_edges_ != 0
        && !front_end_
        && (ini_.vsync_adjust != VsyncAdjust::Off
            || svc::video::video_timing::adjusts_resolution(vscale_mode_))) {
        service_family_switch();
        return;
    }
    if (const auto r = apply_family(svc::video::VmodeFamily::Default, 0.0); !r) {
        last_error_ = r.error();
    }
}

std::optional<svc::video::Modeline> VideoPump::edid_mode() {
    if (!spec_.view().empty() || !ini_.spec_pal.empty() || !ini_.spec_ntsc.empty()) {
        return std::nullopt;
    }

    ensure_edid_read();
    const std::span<const std::byte> edid = video_->hdmi().edid().full();
    edid_dvi_ = ini_.dvi_auto && svc::video::edid_sink(edid) == svc::video::EdidSink::Dvi;
    edid_full_hd_ = svc::video::edid_full_hd(edid);
    const auto mode = svc::video::edid_preferred_mode(edid);
    if (mode) {
        std::fprintf(
            stderr,
            "mister: video: EDID preferred mode %ux%u, %.3f MHz%s\n",
            mode->h.active,
            mode->v.active,
            mode->fpix_mhz,
            edid_dvi_ ? ", DVI" : ""
        );
    }
    return mode;
}

svc::video::adv7513::InitOptions VideoPump::init_options() const noexcept {
    svc::video::adv7513::InitOptions o = ini_.init;
    if (edid_dvi_)
        o.dvi_mode = true;
    return o;
}

void VideoPump::publish_core_mode() noexcept {
    if (front_end_)
        return;
    const svc::video::VideoSample& s = video_->info();
    const auto mode = svc::IniScope::VideoMode::at(s.active, refresh_tenths(s));
    if (core_mode_sent_ && *core_mode_sent_ == mode)
        return;
    core_mode_sent_ = mode;
    core_mode_cell_.publish(mode);
}

Ex<void> VideoPump::apply_now() {
    if (!ini_read_)
        load_spec_from_ini();

    composer_.begin(
        PreludeComposer::Inputs{
            .ar_custom = ar_custom_words(ini_.ar_cust),
            .shadow = svc::video::ShadowMaskWord{0x0000},
            .core = core_name_.view(),
            .afilter_default = afilter_default_
        }
    );
    if (filters_pending_) {
        filters_pending_ = false;

        if (sends_filters_)
            load_filters();
    }

    spd_form_ = svc::video::spd_form(ini_.direct_video, ini_.spd_quirk);

    take_edge(seat_.configure(seat_host(), init_options(), spd_inputs(), video_->info()));
    send_picture();

    if (display_id_cell_)
        ensure_edid_read();

    if (output_ == hal::OutputKind::Fixed)
        return {};
    resolve_families();
    return apply_family(svc::video::VmodeFamily::Default, 0.0);
}

void VideoPump::resolve_families() {
    family(svc::video::VmodeFamily::Pal) = FamilyMode{};
    family(svc::video::VmodeFamily::Ntsc) = FamilyMode{};
    edid_dvi_ = false;
    edid_full_hd_ = false;
    if (ini_.direct_video) {
        constexpr std::size_t kPresetDefault = 0;
        constexpr std::size_t kPresetPal240 = 2;
        std::size_t idx = ini_.menu_pal ? kPresetPal240 : kPresetDefault;
        if (ini_.forced_scandoubler)
            ++idx;
        const svc::video::PresetMode& p = svc::video::tvmodes()[idx];
        FamilyMode& def = family(svc::video::VmodeFamily::Default);
        def = FamilyMode{};
        def.configured = true;
        def.stored.mode = svc::video::video_timing::preset_modeline(p);
        families_valid_ = true;
        return;
    }

    if (const auto preferred = edid_mode()) {
        FamilyMode& def = family(svc::video::VmodeFamily::Default);
        def = FamilyMode{};
        def.configured = true;
        def.stored.mode = *preferred;
        def.stored.fully_custom = true;
        families_valid_ = true;
        return;
    }
    const std::string_view def = spec_.view();
    family(svc::video::VmodeFamily::Default) = resolve_one(def, true);
    family(svc::video::VmodeFamily::Pal) = resolve_one(ini_.spec_pal, false);
    family(svc::video::VmodeFamily::Ntsc) = resolve_one(ini_.spec_ntsc, false);
    families_valid_ = true;
}

VideoPump::FamilyMode VideoPump::resolve_one(std::string_view spec, bool count_fallback) {
    FamilyMode out{};
    const bool full_hd = support_fhd_ || edid_full_hd_;
    if (!spec.empty()) {
        if (auto parsed = video_->parse_mode(spec)) {
            out.stored = svc::video::video_timing::store_mode(
                *parsed,
                {.full_hd = full_hd, .pixel_repeat = video_->supports_pr()}
            );
            if (const auto* pick = std::get_if<svc::video::video_timing::PresetPick>(&*parsed)) {
                out.index = VideoModeIndex::from_preset(pick->index);
            } else {
                const auto& custom = std::get<svc::video::video_timing::CustomMode>(*parsed);
                if (custom.raw_pll) {
                    out.have_raw_pll = true;
                    out.raw_pll = *custom.raw_pll;
                }
            }
            out.configured = out.stored.explicitly_requested || out.stored.fully_custom;
            return out;
        }
    }
    if (count_fallback)
        ++stats_.parse_fallbacks;
    out.stored = svc::video::video_timing::preset_fallback(
        {.full_hd = full_hd, .pixel_repeat = video_->supports_pr()}
    );
    constexpr VideoModeIndex kPresetDefault{0};
    constexpr VideoModeIndex kPreset1080p60{8};
    out.index = full_hd ? kPreset1080p60 : kPresetDefault;
    return out;
}

static_assert(
    static_cast<std::size_t>(svc::video::VmodeFamily::Ntsc) + 1u == 3u,
    "families_ holds one FamilyMode per VmodeFamily"
);

VideoPump::FamilyMode& VideoPump::family(svc::video::VmodeFamily f) noexcept {
    return families_[static_cast<std::size_t>(f)];
}

void VideoPump::service_family_switch() {
    namespace vt = svc::video::video_timing;
    if (!families_valid_ || front_end_ || output_ == hal::OutputKind::Fixed)
        return;
    const bool by_resolution = vt::adjusts_resolution(vscale_mode_);
    if (ini_.vsync_adjust == VsyncAdjust::Off && !by_resolution) {
        service_fabric_vrr();
        return;
    }
    const svc::video::VideoSample& s = video_->info();
    const svc::video::FabricTicks vtime = s.vtime;
    const vt::RefreshBand band{.min_hz = ini_.refresh_min, .max_hz = ini_.refresh_max};
    const auto choice = vt::select_family(
        vtime,
        {.switching = ini_.vsync_adjust != VsyncAdjust::Off,
         .have_pal = family(svc::video::VmodeFamily::Pal).configured,
         .have_ntsc = family(svc::video::VmodeFamily::Ntsc).configured}
    );
    ModeShape shape{.mode = family(choice.family).stored.mode};

    if (by_resolution) {
        if (auto adjusted = vt::resolution_adjust(
                shape.mode,
                s,
                vscale_mode_,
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
        }

        shape.keep_buffered = ini_.scanrate_lock
            && vt::rotation_needs_buffered_scaler(shape.mode, std::nullopt, s);
    }
    ++stats_.family_switches;
    if (const auto r = apply_shaped(choice.family, shape); !r) {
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

Ex<void> VideoPump::apply_family(svc::video::VmodeFamily f, double fpix_mhz) {
    return apply_shaped(f, ModeShape{.mode = family(f).stored.mode, .fpix_mhz = fpix_mhz});
}

Ex<void> VideoPump::apply_shaped(svc::video::VmodeFamily f, const ModeShape& shape) {
    const FamilyMode& fm = family(f);

    const bool vrr = plan_vrr_for_apply();
    svc::video::Modeline m = vrr ? svc::video::vrr_stretch(shape.mode, vrr_plan_.range)
                                 : shape.mode;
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
            ++stats_.solve_failures;
            return std::unexpected(Error{Errc::bad_format, ERR_SITE(), fpix_detail(clock)});
        }

        const auto plan = pixel_pll_.plan(*target);
        if (!plan) {
            ++stats_.zero_divider;
            return std::unexpected(Error{Errc::bad_format, ERR_SITE(), fpix_detail(clock)});
        }
        if (plan->approximated)
            ++stats_.approximated;

        if (!adjusted)
            pll_block = plan->block;
    }

    m.fpix_mhz = fpix_mhz;
    svc::video::Modeline::WireOptions wire = ini_.wire;
    wire.use_vrr = vrr;
    if (shape.keep_buffered)
        wire.vsync_align = false;
    const auto r = video_->apply(m, pll_block, wire);
    if (!r) {
        ++stats_.stage_failures;
        return r;
    }
    ++stats_.applies;
    vrr_bit_sent_ = vrr;
    output_lock_ = ini_.vsync_adjust == VsyncAdjust::LowLag && shape.fpix_mhz > 0.0
        ? OutputLock::Locked
        : OutputLock::Free;
    last_apply_ = clock_.now();

    if (seat_.attached() && seat_.init_ok()) {
        pending_mode_ = shape.mode;
        stage_at_ = *last_apply_;
        mode_pending_ = true;
    } else {
        mode_pending_ = false;
    }
    scrw_ = static_cast<std::uint16_t>(shape.mode.h.active);
    scrh_ = static_cast<std::uint16_t>(shape.mode.v.active);
    filters_.on_output_height(svc::video::OutputLines{scrh_});
    publish_scaling_policy();
    return {};
}

}
