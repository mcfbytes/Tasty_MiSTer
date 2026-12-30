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
    explicit WheelForceRelay(infra::OptRef<WheelPlayersCell> players) noexcept : cell_(players) {}

    WheelForceRelay(const WheelForceRelay&) = delete;
    WheelForceRelay& operator=(const WheelForceRelay&) = delete;

    void refresh(svc::input::WheelForce strength, svc::input::IWheelForceOut& out) noexcept;

    void on(
        const proto::LinkEvent::PolledFrame& w,
        svc::input::WheelForce strength,
        svc::input::IWheelForceOut& out
    ) noexcept;

    void on_core_gone(svc::input::WheelForce strength, svc::input::IWheelForceOut& out) noexcept;

private:
    infra::OptRef<WheelPlayersCell> cell_;
    svc::PlayerMask players_{};
};

}
