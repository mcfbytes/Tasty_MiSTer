// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_pump.h"

namespace mister::app {

void VideoPump::service_cec() {
    TASTY_SEAT_BODY(VideoPump);

    if (ini_.cec.enabled && !load_.pending)
        ensure_edid_read();
    const svc::video::HdmiLink& link = video_.hdmi();
    CecPump::Inputs in{.knobs = ini_.cec};
    if (seat_.attached())
        in.io = seat_.io();
    in.edid = link.edid().full();
    in.edid_gen = link.edid().generation();
    in.hdmi_capable = link.hdmi_capable();
    in.apply_owed = load_.pending;
    in.menu_present = menu_present_;
    in.blanked = idle_.blanked();
    in.hdmi_off_enabled = idle_.enabled();
    cec_.serve(in, cec_remote_);
}

}
