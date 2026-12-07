// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_pump.h"

#include "app/input/input_gates_cell.h"
#include "infra/xthread/counter.h"

#include <cstdio>
#include <chrono>
#include <memory>
#include <cerrno>
#include <ctime>
#include <utility>
#include <variant>

#include "app/ini_parse.h"
#include "app/run_policy.h"
#include "hal/fact_field.h"
#include "infra/byte_view.h"
#include "infra/prelude.h"
#include "svc/config.h"
#include "svc/config_parser.h"
#include "svc/video/filter_store.h"
#include "svc/video/pll_solver.h"
#include "svc/vfs.h"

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
    : vfs_(vfs),
      clock_(clock),
      output_(board.output.kind()),
      fabric_tx_(fabric_owns_transmitter(board)),
      seat_(clock, board, i2c, hdmi_int),
      wire_(VideoWire::Wiring{.link_tx = wiring.link_tx, .replies = wiring.replies}),
      audio_(vfs, wire_, wiring.writes),
      composer_({wire_, audio_, clock_, output_}),
      filters_({.vfs = vfs, .wire = wire_, .composer = composer_, .writes = wiring.writes}),
      video_(
          std::in_place,
          svc::video::VideoService::Wiring{
              infra::OptRef<svc::video::VideoService::IVideoWireSink>{composer_},
              infra::OptRef<svc::video::VideoService::IResolutionSampler>{wire_}
          },
          seat_.io()
      ),
      activity_(wiring.activity),
      gates_cell_(wiring.gates),
      ini_cell_(wiring.ini) {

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
    if (e == Adv7513Seat::Edge::Owed)
        pending_ = true;
}

void VideoPump::load_filters() {

    svc::video::ScalerSeeds seeds{};
    seeds[svc::video::ScalerSlotIndex::of(svc::video::VFilter::Horz)] = ini_.vfilter_seeds.horz;
    seeds[svc::video::ScalerSlotIndex::of(svc::video::VFilter::Vert)] = ini_.vfilter_seeds.vert;
    seeds[svc::video::ScalerSlotIndex::of(svc::video::VFilter::Scanlines)] = ini_.vfilter_seeds
                                                                                 .scan;
    seeds[svc::video::ScalerSlotIndex::of(svc::video::VFilter::Ilace)] = ini_.vfilter_seeds.ilace;
    const auto core = svc::CoreSlug::of(core_name_.view());
    if (!core)
        fatal(Error{Errc::bad_format, ERR_SITE(), 0}, "core name is not a slug");
    std::unique_ptr<svc::video::FilterSet> set = filters_.load(
        VideoFilterDesk::LoadInputs{
            .core = core->view(),
            .seeds = seeds,
            .preset_default = ini_.preset_default,
            .shmask_default = ini_.shmask_default,
            .shmask_mode_default = ini_.shmask_mode_default,
            .direct_video = ini_.direct_video
        }
    );
    filter_mode_ = filters_.filter_mode();
    composer_.take_filters(std::move(set));
    ++stats_.filter_loads;
    publish_scaling_policy();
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
    composer_.arm(front_end_);
    filters_.on_load_edge();
    seat_.on_core_loaded(seat_host());
    video_->reset_resolution_gate();
    geo_edges_ = 0;
    geo_gen_seen_ = video_->resolution_generation();
    scaler_caps_ = svc::ScalerCaps{};
    overflow_seen_ = svc::video::Resolution{};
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
        service_family_switch();
        note_downscale_overflow();

        if (spd_form_ == svc::video::SpdForm::Dv1 || spd_form_ == svc::video::SpdForm::Dv1Menu) {
            seat_.update_spd(seat_host(), spd_inputs(), video_->info());
        }
    }
    take_edge(seat_.hotplug(seat_host(), ini_.init));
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
    const svc::video::Resolution pic = video_->info().picture();
    const svc::video::Resolution frame{.width = scrw_, .height = scrh_};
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

    const svc::IniCatalog cat = ini_cell_.sample().value;
    auto bytes = read_ini_whole(vfs_, cat.active_name());
    if (!bytes) {
        ini_ = absent_video_ini(ini_force_, ini_);
        afilter_default_.clear();
        return;
    }

    svc::config_parser::PassNames names{};
    const auto parsed = svc::config_parser::parse_two_pass(
        infra::as_text(std::span(*bytes)),
        names
    );
    ini_ = parse_video_ini(parsed.value, ini_force_);
    afilter_default_ = parsed.values().afilter_default;
    idle_.set_timeout_minutes(std::chrono::minutes{parsed.values().hdmi_off});
    if (fabric_tx_ && parsed.values().hdmi_off != 0 && !hdmi_off_noted_) {
        hdmi_off_noted_ = true;
        std::fprintf(
            stderr,
            "mister: video: hdmi_off is not honoured: the fabric owns the HDMI "
            "transmitter, so no power pin is written\n"
        );
    }

    const std::string_view spec{parsed.values().video_mode};
    if (spec.empty())
        return;
    if (override_latched_)
        return;
    latch_spec(spec);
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

        if (output_ == hal::OutputKind::Negotiated)
            load_filters();
    }

    spd_form_ = svc::video::spd_form(ini_.direct_video, ini_.spd_quirk);

    take_edge(seat_.configure(seat_host(), ini_.init, spd_inputs(), video_->info()));

    if (output_ == hal::OutputKind::Fixed)
        return {};
    resolve_families();
    return apply_family(svc::video::VmodeFamily::Default, 0.0);
}

void VideoPump::resolve_families() {
    family(svc::video::VmodeFamily::Pal) = FamilyMode{};
    family(svc::video::VmodeFamily::Ntsc) = FamilyMode{};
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
    const std::string_view def = spec_.view();
    family(svc::video::VmodeFamily::Default) = resolve_one(def, true);
    family(svc::video::VmodeFamily::Pal) = resolve_one(ini_.spec_pal, false);
    family(svc::video::VmodeFamily::Ntsc) = resolve_one(ini_.spec_ntsc, false);
    families_valid_ = true;
}

VideoPump::FamilyMode VideoPump::resolve_one(std::string_view spec, bool count_fallback) {
    FamilyMode out{};
    if (!spec.empty()) {
        if (auto parsed = video_->parse_mode(spec)) {
            out.stored = svc::video::video_timing::store_mode(
                *parsed,
                {.full_hd = support_fhd_, .pixel_repeat = video_->supports_pr()}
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
        {.full_hd = support_fhd_, .pixel_repeat = video_->supports_pr()}
    );
    constexpr VideoModeIndex kPresetDefault{0};
    constexpr VideoModeIndex kPreset1080p60{8};
    out.index = support_fhd_ ? kPreset1080p60 : kPresetDefault;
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
    if (!families_valid_ || front_end_ || output_ == hal::OutputKind::Fixed)
        return;
    if (ini_.vsync_adjust == VsyncAdjust::Off)
        return;
    const std::uint32_t vtime = video_->info().vtime;
    const auto choice = svc::video::video_timing::select_family(
        vtime,
        {.switching = ini_.vsync_adjust != VsyncAdjust::Off,
         .have_pal = family(svc::video::VmodeFamily::Pal).configured,
         .have_ntsc = family(svc::video::VmodeFamily::Ntsc).configured}
    );
    double fpix_mhz = 0.0;
    if (choice.adjustable) {
        if (const auto est = svc::video::video_timing::estimate_fpix(
                family(choice.family).stored.mode,
                vtime,
                {.min_hz = ini_.refresh_min, .max_hz = ini_.refresh_max}
            )) {
            fpix_mhz = *est;
        }
    }
    ++stats_.family_switches;
    if (const auto r = apply_family(choice.family, fpix_mhz); !r) {
        last_error_ = r.error();
        return;
    }

    video_->request_force_sample();
}

Ex<void> VideoPump::apply_family(svc::video::VmodeFamily f, double fpix_mhz) {
    const FamilyMode& fm = family(f);
    const bool adjusted = fpix_mhz > 0.0;
    const double clock = adjusted ? fpix_mhz : fm.stored.mode.fpix_mhz;

    stats_.last_mode_index = fm.index;
    stats_.last_fpix_khz = fpix_khz(clock);

    svc::video::PllBlock pll_block{};
    if (fm.have_raw_pll && !adjusted) {
        pll_block = fm.raw_pll;
    } else {
        const auto p = svc::video::pll::solve(clock);
        if (!p) {
            ++stats_.solve_failures;
            return std::unexpected(Error{Errc::bad_format, ERR_SITE(), fpix_detail(clock)});
        }
        if (!pll_usable(*p)) {
            ++stats_.zero_divider;
            return std::unexpected(Error{Errc::bad_format, ERR_SITE(), fpix_detail(clock)});
        }
        if (p->approximated)
            ++stats_.approximated;

        if (!adjusted)
            pll_block = svc::video::pll::block(*p);
    }

    svc::video::Modeline m = fm.stored.mode;
    m.fpix_mhz = fpix_mhz;
    const auto r = video_->apply(m, pll_block, ini_.wire);
    if (!r) {
        ++stats_.stage_failures;
        return r;
    }
    ++stats_.applies;
    output_lock_ = ini_.vsync_adjust == VsyncAdjust::LowLag && adjusted ? OutputLock::Locked
                                                                        : OutputLock::Free;
    last_apply_ = clock_.now();

    if (seat_.attached() && seat_.init_ok()) {
        pending_mode_ = fm.stored.mode;
        stage_at_ = *last_apply_;
        mode_pending_ = true;
    } else {
        mode_pending_ = false;
    }
    scrw_ = static_cast<std::uint16_t>(fm.stored.mode.h.active);
    scrh_ = static_cast<std::uint16_t>(fm.stored.mode.v.active);
    filters_.on_output_height(svc::video::OutputLines{scrh_});
    publish_scaling_policy();
    return {};
}

}
