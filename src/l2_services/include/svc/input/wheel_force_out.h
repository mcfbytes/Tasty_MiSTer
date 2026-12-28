// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proto/user_io/wheel_forces.h"
#include "svc/input/wheel_types.h"
#include "svc/types.h"

namespace mister::svc::input {

class IWheelForceOut {
public:
    [[nodiscard]] virtual PlayerMask wheel_players() const noexcept = 0;

    virtual void drive_wheels(
        PlayerIndex player,
        const proto::user_io::WheelForces& forces,
        WheelForce strength
    ) noexcept = 0;

    virtual void release_wheels(PlayerMask but, WheelForce strength) noexcept = 0;

protected:
    IWheelForceOut() = default;
    IWheelForceOut(const IWheelForceOut&) = default;
    IWheelForceOut& operator=(const IWheelForceOut&) = default;
    ~IWheelForceOut() = default;
};

}
