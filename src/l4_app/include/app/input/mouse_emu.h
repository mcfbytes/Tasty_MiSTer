// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "proto/types.h"
#include "svc/input/engine_types.h"
#include "svc/input/key_event.h"
#include "svc/input/packed_keys.h"
#include "svc/input/pointer_rules.h"
#include "svc/types.h"

namespace mister::svc::input {
class InputDevice;
}

namespace mister::app::input {

class MouseEmu {
    TASTY_SEAT_RESIDENT(Input);

public:
    void set_rules(svc::input::PointerRules rules) noexcept;

    [[nodiscard]] bool on_report(
        const svc::input::InputDevice& d,
        svc::input::KbdEmu mode,
        bool osd_visible
    ) noexcept;

    [[nodiscard]] std::optional<svc::MouseMotion> tick(
        os::RawMonotonicClock::time_point now
    ) noexcept;

    [[nodiscard]] proto::MouseButtons buttons() const noexcept { return buttons_; }

    [[nodiscard]] infra::ParkTimeout bound(os::RawMonotonicClock::time_point now) const noexcept;

private:
    [[nodiscard]] bool take_(const svc::input::SysWords& sys, svc::input::KeyEvent e) noexcept;

    void release_() noexcept;

    svc::input::PointerRules rules_{};
    svc::input::KbdEmu mode_ = svc::input::KbdEmu::Off;
    bool enabled_ = true;
    bool sniper_ = false;
    bool toggle_down_ = false;
    proto::MouseButtons buttons_{};
    svc::MouseMotion held_{};
    std::optional<os::RawMonotonicClock::time_point> next_step_{};
};

}
