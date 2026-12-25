// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/scaling_desk.h"

#include <cstdio>

#include "app/output_pixels.h"

namespace mister::app {

void ScalingDesk::on_apply(const svc::video::Modeline& programmed) noexcept {
    TASTY_SEAT_BODY(ScalingDesk);
    scrw_ = static_cast<std::uint16_t>(programmed.h.active);
    scrh_ = static_cast<std::uint16_t>(programmed.v.active);
    pixel_repeat_ = programmed.pixel_repeat;
}

OutputSize ScalingDesk::output_size() const noexcept {
    return OutputSize{OutputPixels::of(scrw_), OutputPixels::of(scrh_)};
}

svc::Resolution ScalingDesk::named_size() const noexcept {
    constexpr std::uint32_t kRepeated = 2;
    return svc::Resolution{.width = pixel_repeat_ ? scrw_ * kRepeated : scrw_, .height = scrh_};
}

svc::video::OutputLines ScalingDesk::output_lines() const noexcept {
    return svc::video::OutputLines{scrh_};
}

void ScalingDesk::set_vscale(svc::VscaleMode mode, svc::video::VscaleBorder border) noexcept {
    TASTY_SEAT_BODY(ScalingDesk);
    vscale_mode_ = mode;
    vscale_border_ = border;
}

ScalingDesk::CapsMove ScalingDesk::take_caps(std::optional<svc::ScalerCaps> answered) {
    TASTY_SEAT_BODY(ScalingDesk);
    if (!answered || answered->same_features(per_load_.caps))
        return CapsMove::None;
    const bool reshaped = answered->downscale() != per_load_.caps.downscale();
    per_load_.caps = *answered;
    if (!per_load_.caps.downscale()) {
        std::fprintf(
            stderr,
            "mister: scaler: no downscale path (0x20 reply %s): the HDMI window is held at "
            "or above the core's picture\n",
            per_load_.caps.word().text().c_str()
        );
    }
    if (!per_load_.caps.vga_scaler()) {
        std::fprintf(
            stderr,
            "mister: scaler: no scaled analog output (0x20 reply %s): vga_scaler is "
            "ignored, the analog output shows the core's own picture\n",
            per_load_.caps.word().text().c_str()
        );
    }
    return reshaped ? CapsMove::Downscale : CapsMove::Features;
}

void ScalingDesk::note_overflow(svc::Resolution picture) {
    TASTY_SEAT_BODY(ScalingDesk);
    if (per_load_.caps.downscale() || scrw_ == 0 || scrh_ == 0)
        return;
    const svc::Resolution frame{.width = scrw_, .height = scrh_};
    if (picture.width <= frame.width && picture.height <= frame.height)
        return;
    if (picture == per_load_.overflow_seen)
        return;
    per_load_.overflow_seen = picture;
    std::fprintf(
        stderr,
        "mister: scaler: the core's %ux%u picture exceeds the %ux%u HDMI frame and this "
        "core has no downscale path; set a video_mode of at least %ux%u\n",
        picture.width,
        picture.height,
        frame.width,
        frame.height,
        picture.width,
        picture.height
    );
}

bool ScalingDesk::compose_yc(
    const svc::video::VideoSample& s,
    svc::video::YcOutput out,
    svc::video::NtscMode mode
) noexcept {
    TASTY_SEAT_BODY(ScalingDesk);
    const svc::video::YcPars next = svc::video::yc_pars(s, out, mode);
    if (next == yc_)
        return false;
    yc_ = next;
    return true;
}

svc::video::ScalingPolicy ScalingDesk::policy(bool front_end) const noexcept {
    svc::video::ScalingPolicy p{};
    p.scrw = scrw_;
    p.scrh = scrh_;
    p.vscale_mode = vscale_mode_;
    p.vscale_border = vscale_border_;
    p.yc = yc_;
    p.filter_mode = per_load_.filter_mode;
    p.front_end = front_end;
    p.scaler = per_load_.caps;
    return p;
}

}
