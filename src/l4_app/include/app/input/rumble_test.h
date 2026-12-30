// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/types.h"

namespace mister::svc::input {
class IRumbleOut;
class InputDevice;
}

namespace mister::app::input {

class RumbleRelay;

class RumbleTest {
    TASTY_SEAT_RESIDENT(Input);

public:
    void on_report(
        const svc::input::InputDevice& d,
        svc::PlayerIndex player,
        RumbleRelay& relay,
        svc::input::IRumbleOut& out
    ) noexcept;

    void stop(RumbleRelay& relay, svc::input::IRumbleOut& out) noexcept;

private:
    struct Hand {
        bool armed = false;
        bool driven = false;
    };

    infra::IndexedArray<Hand, svc::kMaxPlayers, svc::PlayerIndex> hands_{};
};

}
