// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/types.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/engine_types.h"

namespace mister::app::input {

[[nodiscard]] constexpr hal::LinkWord board_leds_word(svc::input::KbdEmu mode) noexcept {
    constexpr hal::LinkWord kOvertakesTwo{0x6000};
    switch (mode) {
        case svc::input::KbdEmu::Joy0:
            return kOvertakesTwo.with(hal::LinkWord{0x20});
        case svc::input::KbdEmu::Joy1:
            return kOvertakesTwo.with(hal::LinkWord{0x40});
        case svc::input::KbdEmu::Mouse:
            return kOvertakesTwo.with(hal::LinkWord{0x60});
        case svc::input::KbdEmu::Off:
            break;
    }
    return kOvertakesTwo;
}

class KbdLights {
    TASTY_SEAT_RESIDENT(Input);

public:
    void on_core_word(hal::LinkWord word) noexcept;

    void on_core_gone() noexcept;
    void set_mode(svc::input::KbdEmu mode) noexcept;

    void set_machine_caps(bool on) noexcept;

    void set_guest_caps(std::optional<bool> on) noexcept;
    [[nodiscard]] svc::input::LockLeds level() const noexcept;

private:
    [[nodiscard]] svc::input::LockLeds host_level_() const noexcept;

    hal::LinkWord core_word_{};
    svc::input::KbdEmu mode_ = svc::input::KbdEmu::Off;
    bool machine_caps_ = false;
    std::optional<bool> guest_caps_{};
};

}
