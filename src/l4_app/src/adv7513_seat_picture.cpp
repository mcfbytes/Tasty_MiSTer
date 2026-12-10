// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/adv7513_seat.h"

#include "svc/video/adv7513_spare_packet.h"

namespace mister::app {

void Adv7513Seat::send_picture(Host h, const svc::video::PictureRegs& regs) {
    TASTY_SEAT_BODY(Adv7513Seat);
    if (!adv_ || !init_ok_)
        return;
    if (picture_sent_ && *picture_sent_ == regs)
        return;

    picture_sent_.reset();
    if (auto r = adv_->set_csc(regs.csc); !r) {
        h.last_error = r.error();
        return;
    }
    if (auto r = svc::video::adv7513::send_spare(
            *adv_,
            svc::video::adv7513::SpareSlot::Hdr,
            regs.hdr
        );
        !r) {
        h.last_error = r.error();
        return;
    }
    picture_sent_ = regs;
}

}
