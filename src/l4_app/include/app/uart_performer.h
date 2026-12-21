// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/uart_handoff.h"
#include "app/uart_mode.h"
#include "infra/tally.h"
#include "infra/xthread/counter.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::app {

class UartPerformer {
    TASTY_SEAT_RESIDENT(Ui);

public:
    void on(const UartHandoff::Mode& a);
    void on(const UartHandoff::MidiLink& a);
    void misrouted(const UartHandoff& h) noexcept;

    struct Stats {
        infra::Tally script_spawns{};
        infra::Tally script_failures{};
        infra::Tally script_nonzero{};
        infra::Tally handoff_misrouted{};
    };

    Stats stats() const noexcept {
        return {
            infra::Tally{script_spawns_.get()},
            infra::Tally{script_failures_.get()},
            infra::Tally{script_nonzero_.get()},
            infra::Tally{handoff_misrouted_.get()}
        };
    }

private:
    xthread::Counter script_spawns_{}, script_failures_{}, script_nonzero_{}, handoff_misrouted_{};
};

}
