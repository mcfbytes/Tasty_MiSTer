// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>

#include "app/prelude_composer.h"
#include "app/video_pump_stats.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/prelude.h"
#include "hal/hdmi_int.h"
#include "hal/video_out_decl.h"
#include "os/clock.h"
#include "os/nanosleep_delay.h"
#include "os/types.h"
#include "svc/video/adv7513_breaker.h"
#include "svc/video/adv7513_bus.h"
#include "svc/video/adv7513_init_options.h"
#include "svc/video/adv7513_io.h"
#include "svc/video/adv7513_linux_adapter.h"
#include "svc/video/adv7513_probe_report.h"
#include "svc/video/adv7513_sub_map.h"
#include "svc/video/dv1_spd.h"
#include "svc/video/i2c_adapter.h"
#include "svc/video/modeline.h"
#include "svc/video/picture_regs.h"
#include "svc/video/vrr.h"
#include "svc/types.h"

namespace mister::svc::video {
class HdmiLink;
struct VideoSample;
}

namespace mister::app {

class Adv7513Seat final : public hal::IHdmiInterrupt {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Host {
        svc::video::HdmiLink& hdmi;
        PreludeComposer::Answers answers;
    };

    enum class Edge : std::uint8_t { None, Lost, Owed };

    struct [[nodiscard]] Out {
        Edge edge = Edge::None;
        std::optional<VideoI2cOutcome> outcome{};
        std::optional<Error> error{};
    };

    struct [[nodiscard]] ModeOut {
        std::optional<VideoI2cOutcome> outcome{};
        std::optional<Error> error{};
    };

    struct Spd {
        std::string_view name;
        svc::video::SpdForm form = svc::video::SpdForm::None;
        proto::RotationDir dir{};
        bool menu_present = false;
    };

    static constexpr std::chrono::milliseconds kReprobeFirstMs{1'000};
    static constexpr std::chrono::milliseconds kReprobeMaxMs{64'000};

    Adv7513Seat(
        const os::IClock& clock,
        const hal::VideoOutDecl& board,
        infra::OptRef<svc::video::adv7513::II2cAdapter> i2c,
        const hal::IHdmiInterrupt& hdmi_int
    ) noexcept;

    Adv7513Seat(const Adv7513Seat&) = delete;
    Adv7513Seat& operator=(const Adv7513Seat&) = delete;

    [[nodiscard]] svc::video::adv7513::Io io() noexcept;

    bool hdmi_int_asserted() const override;

    void on_core_loaded(Host h);

    void owe_init() noexcept { init_pending_ = true; }

    Out configure(
        Host h,
        const svc::video::adv7513::InitOptions& init,
        const Spd& spd,
        const svc::video::VideoSample& sample
    );

    Out recover();

    Out hotplug(Host h, const svc::video::adv7513::InitOptions& init);

    Out update_spd(const Spd& spd, const svc::video::VideoSample& sample);

    Out send_picture(const svc::video::PictureRegs& regs);

    Out send_vrr(const svc::video::VrrPackets& packets);

    [[nodiscard]] bool freesync_live() const noexcept {
        return vrr_sent_ && vrr_sent_->freesync_spd.has_value();
    }

    ModeOut program_mode(const svc::video::Modeline& m);

    struct BusReport {
        infra::Tally writes{};
        infra::Tally errors{};
        std::optional<os::I2cReg> fail_reg{};
        std::optional<os::I2cReg> spd_fail_reg{};
        std::optional<svc::video::adv7513::I2cBreaker::Failure> first{};
        svc::OsErrno last_errno{};
        infra::Tally trips{};
        bool breaker_open = false;
        infra::Tally verify_errors{};
        infra::Tally poll_errors{};
        infra::Tally reprobes{};
        infra::Tally spd_sends{};
        infra::Tally spd_disables{};
        infra::Tally spd_dv1_sends{};
        infra::Tally spd_dv1_nowidth{};
        infra::Tally spd_noname{};
    };

    [[nodiscard]] BusReport report() const noexcept;

    static void apply(const BusReport& r, VideoPumpStats& stats) noexcept;

    const svc::video::adv7513::ProbeReport& probe() const noexcept { return probe_; }

    bool attached() const noexcept { return adv_.has_value(); }

    [[nodiscard]] infra::OptRef<svc::video::adv7513::Adv7513Bus> bus() noexcept {
        if (!adv_)
            return {};
        return infra::OptRef<svc::video::adv7513::Adv7513Bus>{*adv_};
    }

    bool init_ok() const noexcept { return init_ok_; }

private:
    bool attach(Out& out);
    void schedule_reprobe() noexcept;
    void observe_bus() noexcept;
    [[nodiscard]] BusReport fold_bus() const noexcept;
    void send_spd(Out& out, const Spd& spd, const svc::video::VideoSample& sample);

    const os::IClock& clock_;
    hal::VideoOutDecl board_;
    const hal::IHdmiInterrupt& hdmi_int_;

    svc::video::adv7513::LinuxAdapter i2c_backend_{};
    svc::video::adv7513::II2cAdapter& adapter_;

    svc::video::adv7513::I2cBreaker breaker_;

    svc::video::adv7513::SubMap main_map_;
    svc::video::adv7513::SubMap edid_map_;
    svc::video::adv7513::SubMap cec_map_;
    os::NanosleepDelay delay_{};

    std::optional<svc::video::adv7513::Adv7513Bus> adv_{};
    svc::video::adv7513::ProbeReport probe_{};

    bool probed_ = false;
    bool fabric_owned_ = false;
    os::RawMonotonicClock::time_point next_probe_{};
    std::chrono::milliseconds probe_backoff_ms_ = kReprobeFirstMs;
    os::RawMonotonicClock::time_point attached_{};

    BusReport bus_{};

    std::optional<svc::video::PictureRegs> picture_sent_{};
    std::optional<svc::video::VrrPackets> vrr_sent_{};

    infra::Tally writes_base_{};
    infra::Tally errors_base_{};
    bool init_pending_ = false;
    bool init_ok_ = false;

    bool ints_armed_ = false;
    PreludeCompletions prelude_done_seen_{};
    svc::Generation hpd_gen_seen_{};
    svc::Generation audio_gen_seen_{};
    os::RawMonotonicClock::time_point next_hpd_{};
};

}
