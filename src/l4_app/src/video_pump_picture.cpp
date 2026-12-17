// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_pump.h"

#include "svc/video/picture_regs.h"
#include "svc/video/yc_pars.h"

namespace mister::app {

void VideoPump::send_picture() {
    TASTY_SEAT_BODY(VideoPump);

    compose_yc();
    if (!seat_.attached() || !seat_.init_ok())
        return;
    take_edge(seat_.send_picture(svc::video::picture_regs(ini_.picture, init_options())));
}

void VideoPump::compose_yc() noexcept {
    TASTY_SEAT_BODY(VideoPump);
    if (!scaling_.compose_yc(video_->info(), ini_.yc_output, ini_.ntsc_mode))
        return;
    publish_scaling_policy();
    video_->request_force_sample();
}

}
