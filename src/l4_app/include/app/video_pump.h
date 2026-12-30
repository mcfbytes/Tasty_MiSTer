// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "app/adv7513_seat.h"
#include "app/audio_pump.h"
#include "app/audio_lend.h"
#include "app/cec_pump.h"
#include "app/display_id.h"
#include "app/prelude_composer.h"
#include "app/picture_place_desk.h"
#include "app/video_filter_desk.h"
#include "infra/opt_ref.h"
#include "app/event.h"
#include "app/idle_blank.h"
#include "app/mode_resolver.h"
#include "app/core_mode_cell.h"
#include "app/video_ini_cell.h"
#include "app/output_geometry.h"
#include "app/output_lock.h"
#include "app/core_name.h"
#include "app/scaling_desk.h"
#include "app/session_identity.h"
#include "app/video_geometry_record.h"
#include "app/video_ini.h"
#include "app/video_modes.h"
#include "app/video_pump_cells.h"
#include "app/video_pump_stats.h"
#include "app/video_stager.h"
#include "app/video_wire_cells.h"
#include "app/vrr_link.h"
#include "cores/core_folders.h"
#include "infra/xthread/coworker.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "os/clock.h"
#include "os/uinput_remote.h"
#include "infra/prelude.h"
#include "hal/hdmi_int.h"
#include "hal/pixel_clock_reach.h"
#include "hal/pixel_pll.h"
#include "hal/video_out_decl.h"
#include "svc/video/adv7513_probe_report.h"
#include "svc/video/modeline.h"
#include "svc/video/video_sample.h"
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

    bool places_picture = false;
    cores::FolderName spd{};

    bool shows_own_framebuffer = false;

    [[nodiscard]] static VideoLoadIdentity of(const std::optional<SessionIdentity>& id) noexcept {
        if (!id)
            return {};
        return VideoLoadIdentity{
            id->core.view(),
            home_name(*id),
            id->rotation,
            id->policy().places_picture,
            folders_of(*id).save,
            id->policy().shows_own_framebuffer
        };
    }
};

class VideoPump : public IOutputGeometry,
                  public xthread::ICoworker,
                  public svc::video::VideoService::IVideoWireSink {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::size_t kSpecMax = 1024;

    struct Wiring {
        const xthread::Counter& activity;
        const input::InputGatesCell& gates;
        LinkTxChannel<SeatTag::Ui>& link_tx;
        const VideoIniCell& video_ini;

        CoreModeCell& core_mode;

        VideoPumpCells& cells;

        VideoWireCells& wire_cells;

        const hal::IPixelPll& pixel_pll;

        infra::OptRef<const hal::PixelClockReachCell> pixel_clock{};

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
        places_.abandon();
    }

    [[nodiscard]] bool i2c_held() const noexcept { return i2c_held_; }

    void on_core_loaded(const VideoLoadIdentity& id, bool front_end);
    void on_session_over();

    VideoStager& stager() noexcept { return video_stager_; }

    PreludeComposer& prelude() noexcept { return composer_; }

    const PreludeComposer& prelude() const noexcept { return composer_; }

    AudioPump& audio() noexcept { return audio_; }

    [[nodiscard]] AudioLend audio_lend() noexcept { return {audio_, video_stager_}; }

    VideoFilterDesk& filters() noexcept { return filters_; }

    const VideoFilterDesk& filters() const noexcept { return filters_; }

    PicturePlaceDesk& picture_place() noexcept { return places_; }

    svc::video::VideoService::IVideoWireSink& mode_sink() noexcept { return *this; }

    [[nodiscard]] Ex<void> publish(proto::UioOp op, std::span<const hal::LinkWord> words) override {
        TASTY_SEAT_BODY(VideoPump);
        return composer_.publish(op, words, video_stager_);
    }

    void on_frame_reply(const proto::LinkEvent::FrameReply& r) noexcept;

    using GeometryRecord = VideoGeometryRecord;

    [[nodiscard]] GeometryRecord geometry_record() const noexcept {
        return cells_.geometry.sample().value;
    }

    [[nodiscard]] const VideoGeometryCell& geometry_cell() const noexcept {
        return cells_.geometry;
    }

    [[nodiscard]] VideoModes video_modes() const noexcept;

    void resample_geometry() noexcept { video_stager_.request_force(); }

    infra::Tally geometry_polls() const noexcept { return geo_polls_; }

    infra::Tally geometry_edges() const noexcept { return load_.geo_edges; }

    void publish_scaling_policy() noexcept;

    void set_vscale(svc::VscaleMode mode, svc::video::VscaleBorder border) noexcept {
        scaling_.set_vscale(mode, border);
        publish_scaling_policy();
    }

    void set_support_fhd(bool v) noexcept { support_fhd_ = v; }

    void apply_run_policy(const RunPolicy& policy) noexcept;

    [[nodiscard]] VsyncAdjust vsync_adjust() const noexcept { return ini_.vsync_adjust; }

    [[nodiscard]] bool direct_video() const noexcept { return ini_.direct_video; }

    [[nodiscard]] std::uint8_t direct_video_ini() const noexcept { return ini_.direct_video_ini; }

    [[nodiscard]] bool hdmi_sink_detached() const noexcept;

    [[nodiscard]] bool ini_read() const noexcept { return load_.ini_read; }

    [[nodiscard]] OutputSize output_size() const noexcept override {
        TASTY_SEAT_BODY(VideoPump);
        return scaling_.output_size();
    }

    void note_menu_present(bool present) noexcept;

    void set_mode_override(std::string_view spec) noexcept;

    const IdleBlank& idle_blank() const noexcept { return idle_; }

    static constexpr std::int64_t kModeSettleMs = 250;

    const svc::video::adv7513::ProbeReport& i2c_probe() const noexcept { return seat_.probe(); }

    bool i2c_attached() const noexcept { return seat_.attached(); }

    const svc::video::VideoService& video() const noexcept { return video_; }

    svc::video::VideoService& video() noexcept { return video_; }

    using I2cOutcome = VideoI2cOutcome;

    using Stats = VideoPumpStats;

    [[nodiscard]] Stats stats() const noexcept { return cells_.stats.sample().value; }

    [[nodiscard]] const OutputLock& output_lock() const noexcept { return output_lock_; }

    [[nodiscard]] const VideoStatsCell& stats_cell() const noexcept { return cells_.stats; }

    std::optional<Error> last_error() const noexcept { return last_error_; }

    std::string_view resolved_spec() const noexcept { return spec_.view(); }

    [[nodiscard]] std::string_view core_name() const noexcept { return core_name_.view(); }

    [[nodiscard]] std::string_view spd_name() const noexcept { return spd_name_.view(); }

    [[nodiscard]] std::string_view home() const noexcept { return home_name_.view(); }

    [[nodiscard]] proto::RotationDir spd_rotation() const noexcept { return spd_dir_; }

    [[nodiscard]] std::optional<os::RawMonotonicClock::time_point> last_apply() const noexcept {
        return last_apply_;
    }

private:
    void set_core_name(std::string_view name) noexcept;
    void set_spd_identity(std::string_view name, proto::RotationDir dir) noexcept;
    void set_home_name(std::string_view name) noexcept;
    void arm_load_edge(const VideoLoadIdentity& id, bool front_end);
    using FamilyMode = ModeResolver::FamilyMode;

    struct LoadEdge {
        bool pending = false;
        bool ini_read = false;
        bool front_end = false;
        bool filters_pending = false;

        std::optional<ModeResolver::Families> families{};

        bool edid_read = false;
        bool edid_dvi = false;

        std::optional<svc::IniScope::VideoMode> core_mode_sent{};
        infra::Tally geo_edges{};
        svc::Generation geo_gen_seen{};

        VrrLink vrr{};

        bool may_show_framebuffer = false;
        bool core_framebuffer = false;
        bool framebuffer_moved = false;

        std::optional<svc::video::Modeline> programmed{};

        hal::PixelClockReach clock = hal::PixelClockReach::FollowsMode;

        [[nodiscard]] bool clock_fixed() const noexcept {
            return clock == hal::PixelClockReach::FixedAtRow;
        }
    };

    void note_i2c(I2cOutcome o) noexcept;
    [[nodiscard]] Adv7513Seat::Host seat_host() noexcept;

    void take_edge(const Adv7513Seat::Out& out) noexcept;

    void take_mode(const Adv7513Seat::ModeOut& out) noexcept;
    [[nodiscard]] Ex<void> apply_now();

    [[nodiscard]] const ModeResolver::Families& resolve_families();

    [[nodiscard]] hal::PixelClockMhz held_scanrate_clock(
        const svc::video::Modeline& mode,
        hal::PixelClockMhz exact
    ) const noexcept;

    [[nodiscard]] Ex<void> apply_family(const FamilyMode& fm, double fpix_mhz);

    struct ModeShape {
        svc::video::Modeline mode{};
        double fpix_mhz = 0.0;
        bool reshaped = false;
        bool keep_buffered = false;
    };

    [[nodiscard]] ModeShape with_trim_room_(
        const ModeShape& shape,
        svc::video::FabricTicks vtime
    ) const;

    [[nodiscard]] Ex<void> apply_shaped(const FamilyMode& fm, const ModeShape& shape);

    void service_family_switch();

    [[nodiscard]] bool move_core_framebuffer_();
    void service_recovery();
    void service_mode_phase();

    void service_idle_blank();

    void service_scaler_caps();
    void load_spec_from_ini();

    void follow_video_ini();

    void project_video_ini();

    void reapply_live();

    [[nodiscard]] svc::video::adv7513::InitOptions init_options() const noexcept;

    void publish_core_mode() noexcept;

    void load_filters();

    void reseed_filters();

    void service_place();

    [[nodiscard]] VideoFilterDesk::LoadInputs filter_inputs(std::string_view core) const noexcept;
    void latch_spec(std::string_view spec) noexcept;

    void service_cec();

    void send_picture();

    void compose_yc() noexcept;

    void send_vrr(const svc::video::Modeline& applied);

    [[nodiscard]] svc::video::VrrSituation vrr_situation() noexcept;

    [[nodiscard]] bool plan_vrr_for_apply();

    void service_fabric_vrr(const ModeResolver::Families& fams);

    void publish_display_id() noexcept;

    void ensure_edid_read();

    [[nodiscard]] Adv7513Seat::Spd spd_inputs() const noexcept;

    [[nodiscard]] std::optional<svc::video::VideoSample> spd_sample_() const;
    void resend_spd_();

    const os::IClock& clock_;

    const hal::OutputKind output_;

    const bool sends_filters_;

    const bool fabric_tx_;
    const hal::IPixelPll& pixel_pll_;
    infra::OptRef<const hal::PixelClockReachCell> pixel_clock_cell_;

    Adv7513Seat seat_;
    VideoStager video_stager_;
    AudioPump audio_;
    PreludeComposer composer_;
    VideoFilterDesk filters_;
    PicturePlaceDesk places_;
    svc::video::PlacePoll place_sent_ = svc::video::PlacePoll::Off;
    svc::video::VideoService video_{};

    VideoIni ini_{};
    VideoIni::Force ini_force_{};

    std::string afilter_default_{};

    Stats stats_{};

    VideoPumpCells& cells_;
    void publish_monitoring() noexcept;

    struct PublishOnExit {
        VideoPump* self;

        ~PublishOnExit() { self->publish_monitoring(); }
    };

    std::optional<Error> last_error_{};

    bool i2c_held_ = false;
    LoadEdge load_{};
    bool override_latched_ = false;
    bool support_fhd_ = false;
    const xthread::Counter& activity_;
    const input::InputGatesCell& gates_cell_;
    const VideoIniCell& video_ini_cell_;
    CoreModeCell& core_mode_cell_;

    VideoIniCell::Reader video_ini_reader_{};
    VideoIniSnapshot video_ini_body_{};

    input::InputGatesCell::Reader gates_reader_{};
    svc::InputGates gates_{};
    IdleBlank idle_{};

    struct StagedMode {
        svc::video::Modeline mode{};
        os::RawMonotonicClock::time_point at{};
    };

    std::optional<StagedMode> staged_{};
    std::optional<os::RawMonotonicClock::time_point> last_apply_{};
    infra::Tally geo_polls_{};

    ScalingDesk scaling_{};

    os::UinputRemote cec_remote_{};
    CecPump cec_;
    infra::OptRef<DisplayIdCell> display_id_cell_{};

    OutputLock output_lock_ = OutputLock::Free;
    FixedStr<kSpecMax, StrFit::Clip> spec_{};
    CoreName core_name_{};

    CoreName spd_name_{};
    CoreName home_name_{};
    proto::RotationDir spd_dir_{};
    svc::video::SpdForm spd_form_ = svc::video::SpdForm::None;
    bool menu_present_ = false;
    bool hdmi_off_noted_ = false;
};

}
