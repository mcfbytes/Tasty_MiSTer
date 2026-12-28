// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/touchpad_toggle.h"

#include <utility>

#include "svc/input/device_report.h"
#include "svc/input/gun.h"
#include "svc/input/input_device.h"
#include "svc/input/input_service.h"
#include "svc/input/player_slots.h"

namespace mister::app::input {

bool TouchpadToggle::on_report(
    const svc::input::InputDevice& d,
    bool osd_visible,
    svc::input::InputService& svc
) noexcept {
    TASTY_SEAT_BODY(TouchpadToggle);
    const svc::input::DeviceReport& r = d.report();
    if (r.osd_makes == 0 && r.osd_breaks == 0)
        return false;
    const svc::KeyHash pad = svc::input::PlayerSlots::hash_of(d.identity());
    const bool ours = taken_ == pad;
    if (ours)
        taken_.reset();
    if (r.osd_makes == 0)
        return ours;
    if (osd_visible || !svc.touchpad_touched(d))
        return false;
    notice_ = svc::input::gun_mode_notice(svc.toggle_touchpad_gun(d));
    taken_ = pad;
    return true;
}

std::optional<svc::input::InputNotice> TouchpadToggle::take_notice() noexcept {
    TASTY_SEAT_BODY(TouchpadToggle);
    return std::exchange(notice_, std::nullopt);
}

}
