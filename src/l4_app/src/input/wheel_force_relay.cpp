// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/wheel_force_relay.h"

#include <optional>

#include "proto/user_io/poll_shape.h"
#include "proto/user_io/wheel_forces.h"

namespace mister::app::input {

void WheelForceRelay::refresh(svc::input::WheelForce strength) noexcept {
    TASTY_SEAT_BODY(WheelForceRelay);
    if (!cell_)
        return;

    const svc::PlayerMask now = out_.wheel_players().limited_to(
        svc::PlayerCount{proto::user_io::kWheelForcePorts}
    );
    if (now == players_)
        return;
    players_ = now;
    out_.release_wheels(now, strength);
    cell_->publish(now);
}

void WheelForceRelay::on(
    const proto::LinkEvent::PolledFrame& w,
    svc::input::WheelForce strength
) noexcept {
    TASTY_SEAT_BODY(WheelForceRelay);
    const auto forces = proto::user_io::WheelForces::of(w.words);
    if (forces)
        out_.drive_wheels(w.param.player(), *forces, strength);
}

void WheelForceRelay::on_core_gone(svc::input::WheelForce strength) noexcept {
    TASTY_SEAT_BODY(WheelForceRelay);
    out_.release_wheels(svc::PlayerMask{}, strength);
}

}
