// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/input_device.h"
#include "svc/input/input_service.h"

namespace mister::app::input {

class MenuClaim {
    TASTY_SEAT_RESIDENT(Input);

public:
    MenuClaim() = default;
    MenuClaim(const MenuClaim&) = delete;
    MenuClaim& operator=(const MenuClaim&) = delete;

    void on_switch(svc::input::InputService& svc) noexcept;

    void on_core(bool front_end) noexcept;

    [[nodiscard]] bool serve(bool menu_up, svc::input::InputService& svc) noexcept;

    void take(svc::input::InputDevice& d) noexcept {
        if (owns_ && !switching_)
            d.claim_presses();
    }

private:
    bool front_end_ = false;
    bool switching_ = false;
    bool owns_ = false;
};

}
