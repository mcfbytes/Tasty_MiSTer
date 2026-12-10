// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_pump.h"

#include "svc/video/vrr.h"

namespace mister::app {

svc::video::VrrSituation VideoPump::vrr_situation() noexcept {
    const svc::video::VideoSample& s = video_->info();
    const auto caps = composer_.scaler_caps();
    return svc::video::VrrSituation{
        .front_end = front_end_,
        .direct_video = ini_.direct_video,
        .edid_valid = video_->hdmi().edid().current().has_value(),
        .vsync_adjust = ini_.vsync_adjust != VsyncAdjust::Off,
        .core_supports_vrr = caps.has_value() && svc::video::core_signals_vrr(*caps),
        .measured_rate = svc::video::VrrHz::of_frame(s.vtimeh),
        .core_frame = s.vtime
    };
}

bool VideoPump::plan_vrr_for_apply() {

    if (ini_.vrr.mode != svc::video::VrrMode::Off && !front_end_ && !ini_.direct_video)
        ensure_edid_read();
    const svc::video::VrrSituation at = vrr_situation();
    vrr_plan_ = svc::video::plan_vrr(
        ini_.vrr,
        svc::video::vrr_caps(video_->hdmi().edid().full()),
        at
    );
    return svc::video::vrr_on_wire(vrr_plan_, at);
}

void VideoPump::send_vrr(const svc::video::Modeline& applied) {
    TASTY_SEAT_BODY(VideoPump);
    const bool freesync_before = seat_.freesync_live();
    seat_.send_vrr(seat_host(), svc::video::vrr_packets(vrr_plan_, applied));

    if (freesync_before && !seat_.freesync_live()) {
        seat_.update_spd(seat_host(), spd_inputs(), video_->info());
    }

    if (!vrr_bit_sent_ && svc::video::vrr_on_wire(vrr_plan_, vrr_situation())) {
        vrr_reapply_owed_ = true;
    }
}

void VideoPump::service_fabric_vrr() {
    if (vrr_plan_.kind != svc::video::VrrKind::Fabric || !vrr_bit_sent_)
        return;
    if (const auto r = apply_family(svc::video::VmodeFamily::Default, 0.0); !r) {
        last_error_ = r.error();
        return;
    }
    video_->request_force_sample();
}

}
