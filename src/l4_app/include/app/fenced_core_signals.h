// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "infra/prelude.h"
#include "hal/core_signals.h"
#include "proto/link/wire.h"

namespace mister::app {

class FencedCoreSignals final {
    TASTY_SEAT_RESIDENT(RT);

public:
    explicit FencedCoreSignals(hal::ICoreSignals& inner) noexcept : inner_(inner) {}

    void set_core_reset(proto::link::Wire& wire, bool asserted) {
        TASTY_SEAT_BODY(FencedCoreSignals);
        wire.before_reset_line();
        inner_.set_core_reset(asserted);
    }

private:
    hal::ICoreSignals& inner_;
};

}
