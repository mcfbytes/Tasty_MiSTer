// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/vrr_link.h"

namespace mister::app {

bool VrrLink::plan(
    const svc::video::VrrKnobs& knobs,
    const svc::video::VrrCaps& caps,
    const svc::video::VrrSituation& at
) noexcept {
    TASTY_SEAT_BODY(VrrLink);
    plan_ = svc::video::plan_vrr(knobs, caps, at);
    return svc::video::vrr_on_wire(plan_, at);
}

svc::video::Modeline VrrLink::stretch(const svc::video::Modeline& m) const noexcept {
    return svc::video::vrr_stretch(m, plan_.range);
}

svc::video::VrrPackets VrrLink::packets(const svc::video::Modeline& applied) const noexcept {
    return svc::video::vrr_packets(plan_, applied);
}

void VrrLink::note_packets_sent(const svc::video::VrrSituation& at) noexcept {
    TASTY_SEAT_BODY(VrrLink);
    if (!bit_sent_ && svc::video::vrr_on_wire(plan_, at))
        reapply_owed_ = true;
}

bool VrrLink::take_reapply() noexcept {
    TASTY_SEAT_BODY(VrrLink);
    const bool owed = reapply_owed_;
    reapply_owed_ = false;
    return owed;
}

}
