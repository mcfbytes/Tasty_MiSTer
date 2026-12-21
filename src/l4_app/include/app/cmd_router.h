// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/cmd_line.h"
#include "app/cmd_verb_sink.h"
#include "app/hps_framebuffer.h"
#include "app/xml_kind.h"
#include "app/link_tx_channel.h"
#include "app/mgl_pump.h"
#include "app/recorder_control.h"
#include "app/replay/replay_feeder.h"
#include "app/screenshot_pump.h"
#include "app/ui_request.h"
#include "app/ui_request_ring.h"
#include "app/video_pump.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/tally.h"
#include "infra/xthread/rt_stats.h"
#include "infra/seat.h"

namespace mister::app {

static_assert(kCmdLineMax <= VideoPump::kSpecMax, "a FIFO read's spec always fits the latch");

class CmdRouter : public ICmdVerbSink {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        infra::OptRef<MglPump> mgl{};
        VideoPump& video;
        infra::OptRef<HpsFramebuffer> fb{};
        ScreenshotPump& shots;
        mister::app::replay::ReplayFeeder& replay;
        RecorderControl& rec;
        UiRequestRing& ui_requests;
        xthread::RtStats& stats;
    };

    explicit CmdRouter(Wiring wiring) noexcept
        : mgl_(wiring.mgl),
          video_(wiring.video),
          fb_(wiring.fb),
          shots_(wiring.shots),
          replay_(wiring.replay),
          rec_(wiring.rec),
          ui_requests_(wiring.ui_requests),
          stats_(wiring.stats) {}

    bool on(const CmdVerb::LoadCore& v) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        UiRequest::LoadCore req{};
        req.xml = v.kind == CmdVerb::RbfOrMra::Mra ? XmlKind::Mra : XmlKind::Rbf;
        if (!req.path.assign(v.path) || !ui_requests_.push(req)) {
            load_core_drops_.add();
        }
        return true;
    }

    bool on(const CmdVerb::Playlist& v) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        return mgl_ && mgl_->take_playlist(v.path);
    }

    bool on(const Mgl& doc) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        return mgl_ && mgl_->take_parsed(doc);
    }

    bool on(const CmdVerb::VideoMode& v) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        return video_.take_video_mode(v.spec);
    }

    bool on(const CmdVerb::FbCmd& v) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        if (fb_)
            return fb_->take_fb_cmd(v.line);
        return video_.take_fb_cmd(v.line);
    }

    bool on(const CmdVerb::Screenshot& v) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        return shots_.take(v.path, v.scaled);
    }

    bool on(const CmdVerb::VolumeMute& v) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        video_.audio().set_mute(v.on);
        return true;
    }

    bool on(const CmdVerb::VolumeAttenuation& v) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        video_.audio().set_attenuation(v.attenuation);
        return true;
    }

    bool on(const CmdVerb::VolumeNudge& v) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        video_.audio().nudge(v.step);
        return true;
    }

    bool on(const CmdVerb::VolumeToggle&) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        video_.audio().toggle_mute();
        return true;
    }

    bool on(const CmdVerb::RtStats&) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        stats_.dump_requests.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    bool on(const CmdVerb::TasPlay& v) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        return replay_.take_play(
            mister::app::replay::ReplayFeeder::Play{v.movie, v.rom, v.phase, v.lead}
        );
    }

    bool on(const CmdVerb::TasStop&) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        return replay_.take_stop();
    }

    bool on(const CmdVerb::RecStart& v) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        return rec_.take_start(v.path, v.mode, v.opt);
    }

    bool on(const CmdVerb::RecArm& v) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        return rec_.take_arm(v.path, v.mode, v.opt);
    }

    bool on(const CmdVerb::RecStop&) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        return rec_.take_stop();
    }

    bool on(const CmdVerb::RecDisarm&) noexcept override {
        TASTY_SEAT_BODY(CmdRouter);
        return rec_.take_disarm();
    }

    [[nodiscard]] infra::Tally load_core_drops() const noexcept { return load_core_drops_; }

private:
    infra::OptRef<MglPump> mgl_{};
    VideoPump& video_;
    infra::OptRef<HpsFramebuffer> fb_{};
    ScreenshotPump& shots_;
    mister::app::replay::ReplayFeeder& replay_;
    RecorderControl& rec_;
    UiRequestRing& ui_requests_;
    xthread::RtStats& stats_;
    infra::Tally load_core_drops_{};
};

}
