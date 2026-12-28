// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/input/joycon_ask_cell.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/wake_flag.h"
#include "svc/input/joycon_pairs.h"

namespace mister::svc::input {
class InputDevice;
class InputService;
}

namespace mister::app::input {

class JoyConGesture {
    TASTY_SEAT_RESIDENT(Input);

public:
    JoyConGesture(
        svc::input::InputService& svc,
        infra::OptRef<JoyConAskCell> cell,
        xthread::WakeFlag& rebuild
    ) noexcept
        : svc_(svc),
          cell_(cell),
          rebuild_(rebuild) {}

    void on_report(const svc::input::InputDevice& d) noexcept;

private:
    [[nodiscard]] std::optional<svc::input::JoyConAsk> asked_now_() const noexcept;

    svc::input::InputService& svc_;
    infra::OptRef<JoyConAskCell> cell_;
    xthread::WakeFlag& rebuild_;
    bool asked_ = false;
};

}
