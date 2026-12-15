// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "app/adv7513_seat.h"
#include "app/audio_pump.h"
#include "app/cec_pump.h"
#include "app/display_id.h"
#include "app/prelude_composer.h"
#include "app/video_filter_desk.h"
#include "infra/opt_ref.h"
#include "app/event.h"
#include "app/idle_blank.h"
#include "app/core_mode_cell.h"
#include "app/video_ini_cell.h"
#include "app/output_geometry.h"
#include "app/output_lock.h"
#include "app/core_name.h"
#include "app/session_identity.h"
#include "app/video_geometry_record.h"
#include "app/video_ini.h"
#include "app/video_pump_stats.h"
#include "app/video_wire.h"
#include "infra/xthread/coworker.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/video/filter_store.h"
#include "os/clock.h"
#include "os/uinput_remote.h"
#include "infra/prelude.h"
#include "hal/hdmi_int.h"
#include "hal/pixel_pll.h"
#include "hal/video_out_decl.h"
#include "svc/video/adv7513_probe_report.h"
#include "app/input/input_gates_cell.h"
#include "infra/xthread/counter.h"
#include "svc/video/i2c_adapter.h"
#include "svc/resolution.h"
#include "svc/video/stored_mode.h"
#include "svc/video/video_service.h"
#include "svc/video/scaling_policy.h"
#include "svc/video/vrr.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

struct RunPolicy;

struct VideoLoadIdentity {
    std::string_view core;
    std::string_view home;
    proto::RotationDir rotation = proto::RotationDir::None;

    [[nodiscard]] static VideoLoadIdentity of(const std::optional<SessionIdentity>& id) noexcept {
        if (!id)
            return {};
        return VideoLoadIdentity{id->core.view(), home_name(*id), id->rotation};
    }
};

class VideoPump : public IOutputGeometry, public xthread::ICoworker {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::size_t kSpecMax = 1024;

    struct Wiring {
        const xthread::Counter& activity;
        const input::InputGatesCell& gates;
        LinkTxChannel<SeatTag::Ui>& link_tx;
        proto::ILinkRouter& replies;
        const VideoIniCell& video_ini;

        CoreModeCell& core_mode;

        const hal::IPixelPll& pixel_pll;

        infra::OptRef<app::recents::UiWriteLane> writes{};

        infra::OptRef<DisplayIdCell> display_id{};
    };

    VideoPump(
        const svc::Vfs& vfs,
        const os::IClock& clock,
        const hal::VideoOutDecl& board,
        infra::OptRef<svc::video::adv7513::II2cAdapter> i2c,
        const hal::IHdmiInterrupt& hdmi_int,
        Wiring wiring
    ) noexcept;

    VideoPump(const VideoPump&) = delete;
    VideoPump& operator=(const VideoPump&) = delete;

    [[nodiscard]] bool take_video_mode(std::string_view spec) noexcept;

    [[nodiscard]] bool take_fb_cmd(std::string_view line) noexcept;

    void serve() noexcept override;

    void on_pause() noexcept override {
        TASTY_SEAT_BODY(VideoPump);
        i2c_held_ = true;
        composer_.abandon();
        filters_.abandon();
    }

    [[nodiscard]] bool i2c_held() const noexcept { return i2c_held_; }

    void on_core_loaded(const VideoLoadIdentity& id, bool front_end);
    void on_session_over();

    VideoWire& wire() noexcept { return wire_; }

    PreludeComposer& prelude() noexcept { return composer_; }

    const PreludeComposer& prelude() const noexcept { return composer_; }

    AudioPump& audio() noexcept { return audio_; }

    VideoFilterDesk& filters() noexcept { return filters_; }

    const VideoFilterDesk& filters() const noexcept { return filters_; }

    svc::video::VideoService::IVideoWireSink& mode_sink() noexcept { return composer_; }

    void on_frame_reply(const proto::LinkEvent::FrameReply& r) noexcept;

    using GeometryRecord = VideoGeometryRecord;

    [[nodiscard]] GeometryRecord geometry_record() const noexcept {
        return geo_cell_.sample().value;
    }

    [[nodiscard]] const VideoGeometryCell& geometry_cell() const noexcept { return geo_cell_; }

    void resample_geometry() noexcept { video_->request_force_sample(); }

    std::uint32_t geometry_polls() const noexcept { return geo_polls_; }

    std::uint32_t geometry_edges() const noexcept { return geo_edges_; }

    void publish_scaling_policy() noexcept;

    void set_vscale(svc::VscaleMode mode, svc::video::VscaleBorder border) noexcept {
        vscale_mode_ = mode;
        vscale_border_ = border;
        publish_scaling_policy();
    }

    void set_support_fhd(bool v) noexcept { support_fhd_ = v; }

    void apply_run_policy(const RunPolicy& policy) noexcept;

    [[nodiscard]] VsyncAdjust vsync_adjust() const noexcept { return ini_.vsync_adjust; }

    [[nodiscard]] bool direct_video() const noexcept { return ini_.direct_video; }

    [[nodiscard]] std::uint8_t direct_video_ini() const noexcept { return ini_.direct_video_ini; }

    [[nodiscard]] bool hdmi_sink_detached() const noexcept;

    [[nodiscard]] bool ini_read() const noexcept { return ini_read_; }

    [[nodiscard]] OutputSize output_size() const noexcept override {
        TASTY_SEAT_BODY(VideoPump);
        return OutputSize{OutputPixels::of(scrw_), OutputPixels::of(scrh_)};
    }

    void note_menu_present(bool present) noexcept;

    void set_mode_override(std::string_view spec) noexcept;

    const IdleBlank& idle_blank() const noexcept { return idle_; }

    static constexpr std::int64_t kModeSettleMs = 250;

    const svc::video::adv7513::ProbeReport& i2c_probe() const noexcept { return seat_.probe(); }

    bool i2c_attached() const noexcept { return seat_.attached(); }

    const svc::video::VideoService& video() const noexcept { return *video_; }

    svc::video::VideoService& video() noexcept { return *video_; }

    using I2cOutcome = VideoI2cOutcome;

    using Stats = VideoPumpStats;

    [[nodiscard]] Stats stats() const noexcept { return stats_cell_.sample().value; }

    [[nodiscard]] const OutputLock& output_lock() const noexcept { return output_lock_; }

    [[nodiscard]] const VideoStatsCell& stats_cell() const noexcept { return stats_cell_; }

    std::optional<Error> last_error() const noexcept { return last_error_; }

    std::string_view resolved_spec() const noexcept { return spec_.view(); }

    [[nodiscard]] std::string_view core_name() const noexcept { return core_name_.view(); }

    [[nodiscard]] std::string_view spd_name() const noexcept { return spd_name_.view(); }

    [[nodiscard]] proto::RotationDir spd_rotation() const noexcept { return spd_dir_; }

    [[nodiscard]] std::optional<os::RawMonotonicClock::time_point> last_apply() const noexcept {
        return last_apply_;
    }

private:
    void set_core_name(std::string_view name) noexcept;
    void set_spd_identity(std::string_view name, proto::RotationDir dir) noexcept;
    void arm_load_edge(bool front_end);

    struct FamilyMode {
        bool configured = false;
        VideoModeIndex index = kVideoModeIndexCustom;
        svc::video::video_timing::StoredMode stored{};
        bool have_raw_pll = false;
        svc::video::PllBlock raw_pll{};
    };

    void note_i2c(I2cOutcome o) noexcept;
    [[nodiscard]] Adv7513Seat::Host seat_host() noexcept;

    void take_edge(Adv7513Seat::Edge e) noexcept;
    [[nodiscard]] Ex<void> apply_now();

    void resolve_families();
    FamilyMode resolve_one(std::string_view spec, bool count_fallback);
    FamilyMode& family(svc::video::VmodeFamily f) noexcept;

    [[nodiscard]] hal::PixelClockMhz held_scanrate_clock(
        const svc::video::Modeline& mode,
        hal::PixelClockMhz exact
    ) const noexcept;

    [[nodiscard]] Ex<void> apply_family(svc::video::VmodeFamily f, double fpix_mhz);

    struct ModeShape {
        svc::video::Modeline mode{};
        double fpix_mhz = 0.0;
        bool reshaped = false;
        bool keep_buffered = false;
    };

    [[nodiscard]] Ex<void> apply_shaped(svc::video::VmodeFamily f, const ModeShape& shape);

    void service_family_switch();
    void service_recovery();
    void service_mode_phase();

    void service_idle_blank();

    void service_scaler_caps();

    void note_downscale_overflow();
    void load_spec_from_ini();

    void follow_video_ini();

    void project_video_ini();

    void reapply_live();

    [[nodiscard]] std::optional<svc::video::Modeline> edid_mode();

    [[nodiscard]] svc::video::adv7513::InitOptions init_options() const noexcept;

    void publish_core_mode() noexcept;

    void load_filters();

    void reseed_filters();

    [[nodiscard]] VideoFilterDesk::LoadInputs filter_inputs(std::string_view core) const noexcept;
    void latch_spec(std::string_view spec) noexcept;

    void service_cec();

    void send_picture();

    void compose_yc() noexcept;

    void send_vrr(const svc::video::Modeline& applied);

    [[nodiscard]] svc::video::VrrSituation vrr_situation() noexcept;

    [[nodiscard]] bool plan_vrr_for_apply();

    void service_fabric_vrr();

    void publish_display_id() noexcept;

    void ensure_edid_read();

    [[nodiscard]] Adv7513Seat::Spd spd_inputs() const noexcept;

    const os::IClock& clock_;

    const hal::OutputKind output_;

    const bool sends_filters_;

    const bool fabric_tx_;
    const hal::IPixelPll& pixel_pll_;

    Adv7513Seat seat_;
    VideoWire wire_;
    AudioPump audio_;
    PreludeComposer composer_;
    VideoFilterDesk filters_;
    std::optional<svc::video::VideoService> video_;

    VideoIni ini_{};
    VideoIni::Force ini_force_{};

    std::string afilter_default_{};

    Stats stats_{};

    VideoStatsCell stats_cell_{};
    VideoGeometryCell geo_cell_{};
    void publish_monitoring() noexcept;

    struct PublishOnExit {
        VideoPump* self;

        ~PublishOnExit() { self->publish_monitoring(); }
    };

    std::optional<Error> last_error_{};

    bool i2c_held_ = false;
    bool pending_ = false;
    bool ini_read_ = false;
    bool override_latched_ = false;
    bool support_fhd_ = false;
    bool mode_pending_ = false;
    const xthread::Counter& activity_;
    const input::InputGatesCell& gates_cell_;
    const VideoIniCell& video_ini_cell_;
    CoreModeCell& core_mode_cell_;

    VideoIniCell::Reader video_ini_reader_{};
    VideoIniSnapshot video_ini_body_{};

    std::optional<svc::IniScope::VideoMode> core_mode_sent_{};

    bool edid_read_ = false;
    bool edid_dvi_ = false;
    bool edid_full_hd_ = false;

    input::InputGatesCell::Reader gates_reader_{};
    svc::InputGates gates_{};
    IdleBlank idle_{};
    os::RawMonotonicClock::time_point stage_at_{};
    svc::video::Modeline pending_mode_{};
    std::optional<os::RawMonotonicClock::time_point> last_apply_{};
    std::uint32_t geo_polls_ = 0;
    std::uint32_t geo_edges_ = 0;
    svc::Generation geo_gen_seen_{};
    std::uint16_t scrw_ = 0;
    std::uint16_t scrh_ = 0;
    svc::VscaleMode vscale_mode_ = svc::VscaleMode::Fit;
    svc::video::VscaleBorder vscale_border_{};

    svc::video::YcPars yc_{};

    svc::video::VrrPlan vrr_plan_{};
    bool vrr_bit_sent_ = false;
    bool vrr_reapply_owed_ = false;

    os::UinputRemote cec_remote_{};
    CecPump cec_;
    infra::OptRef<DisplayIdCell> display_id_cell_{};
    bool front_end_ = false;

    svc::video::ScalerSlotMode filter_mode_{};
    bool filters_pending_ = false;

    svc::ScalerCaps scaler_caps_{};

    svc::Resolution overflow_seen_{};

    std::array<FamilyMode, 3> families_{};
    bool families_valid_ = false;

    OutputLock output_lock_ = OutputLock::Free;
    FixedStr<kSpecMax, StrFit::Clip> spec_{};
    CoreName core_name_{};

    CoreName spd_name_{};
    proto::RotationDir spd_dir_{};
    svc::video::SpdForm spd_form_ = svc::video::SpdForm::None;
    bool menu_present_ = false;
    bool hdmi_off_noted_ = false;
};

}
