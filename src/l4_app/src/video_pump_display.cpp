// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_pump.h"

#include "svc/video/known_dac.h"

namespace mister::app {

void VideoPump::ensure_edid_read() {
    TASTY_SEAT_BODY(VideoPump);
    if (load_.edid_read || !seat_.attached() || !seat_.init_ok())
        return;
    load_.edid_read = true;
    if (const auto r = video_->hdmi().refresh_edid(); !r)
        last_error_ = r.error();
    publish_display_id();
}

void VideoPump::publish_display_id() noexcept {
    TASTY_SEAT_BODY(VideoPump);
    if (!display_id_cell_ || !video_)
        return;

    display_id_cell_->publish(
        svc::video::DisplayId{.maker = svc::video::edid_maker_id(video_->hdmi().edid().full())}
    );
}

}
