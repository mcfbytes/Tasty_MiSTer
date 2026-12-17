// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_pump.h"

#include "svc/video/vrr.h"

namespace mister::app {

svc::video::VrrSituation VideoPump::vrr_situation() noexcept {
    const svc::video::VideoSample& s = video_->info();
    const auto caps = composer_.scaler_caps();
    return svc::video::VrrSituation{
        .front_end = load_.front_end,
        .direct_video = ini_.direct_video,
        .edid_valid = video_->hdmi().edid().current().has_value(),
        .vsync_adjust = ini_.vsync_adjust != VsyncAdjust::Off,
        .core_supports_vrr = caps.has_value() && svc::video::core_signals_vrr(*caps),
        .measured_rate = svc::video::VrrHz::of_frame(s.vtimeh),
        .core_frame = s.vtime
    };
}

bool VideoPump::plan_vrr_for_apply() {

    if (ini_.vrr.mode != svc::video::VrrMode::Off && !load_.front_end && !ini_.direct_video)
        ensure_edid_read();
    const svc::video::VrrSituation at = vrr_situation();
    return load_.vrr.plan(ini_.vrr, svc::video::vrr_caps(video_->hdmi().edid().full()), at);
}

void VideoPump::send_vrr(const svc::video::Modeline& applied) {
    TASTY_SEAT_BODY(VideoPump);
    const bool freesync_before = seat_.freesync_live();
    take_edge(seat_.send_vrr(load_.vrr.packets(applied)));

    if (freesync_before && !seat_.freesync_live()) {
        take_edge(seat_.update_spd(spd_inputs(), video_->info()));
    }

    load_.vrr.note_packets_sent(vrr_situation());
}

void VideoPump::service_fabric_vrr(const ModeResolver::Families& fams) {
    if (!load_.vrr.follows_core_rate())
        return;
    if (const auto r = apply_family(fams.of(svc::video::VmodeFamily::Default), 0.0); !r) {
        last_error_ = r.error();
        return;
    }
    video_->request_force_sample();
}

}
