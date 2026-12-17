// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/adv7513_seat.h"

#include "svc/video/adv7513_spare_packet.h"

namespace mister::app {

Adv7513Seat::Out Adv7513Seat::send_picture(const svc::video::PictureRegs& regs) {
    TASTY_SEAT_BODY(Adv7513Seat);
    Out out{};
    if (!adv_ || !init_ok_)
        return out;
    if (picture_sent_ && *picture_sent_ == regs)
        return out;

    picture_sent_.reset();
    if (auto r = adv_->set_csc(regs.csc); !r) {
        out.error = r.error();
        return out;
    }
    if (auto r = svc::video::adv7513::send_spare(
            *adv_,
            svc::video::adv7513::SpareSlot::Hdr,
            regs.hdr
        );
        !r) {
        out.error = r.error();
        return out;
    }
    picture_sent_ = regs;
    return out;
}

}
