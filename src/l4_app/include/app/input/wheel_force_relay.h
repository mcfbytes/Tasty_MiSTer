// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/input/wheel_players_cell.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/link_event.h"
#include "svc/input/wheel_force_out.h"
#include "svc/input/wheel_types.h"
#include "svc/types.h"

namespace mister::app::input {

class WheelForceRelay {
    TASTY_SEAT_RESIDENT(Input);

public:
    WheelForceRelay(
        svc::input::IWheelForceOut& out,
        infra::OptRef<WheelPlayersCell> players
    ) noexcept
        : out_(out),
          cell_(players) {}

    WheelForceRelay(const WheelForceRelay&) = delete;
    WheelForceRelay& operator=(const WheelForceRelay&) = delete;

    void refresh(svc::input::WheelForce strength) noexcept;

    void on(const proto::LinkEvent::PolledFrame& w, svc::input::WheelForce strength) noexcept;

    void on_core_gone(svc::input::WheelForce strength) noexcept;

private:
    svc::input::IWheelForceOut& out_;
    infra::OptRef<WheelPlayersCell> cell_;
    svc::PlayerMask players_{};
};

}
