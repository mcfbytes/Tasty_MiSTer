// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/disc/prefetch_wires.h"

namespace mister::svc::disc {

class PrefetchParkAsker {
    TASTY_SEAT_RESIDENT(RT);

public:
    explicit PrefetchParkAsker(PrefetchWires& wires) noexcept
        : wires_(wires),
          ask_(wires.latch.asker()) {}

    PrefetchParkAsker(const PrefetchParkAsker&) = delete;
    PrefetchParkAsker& operator=(const PrefetchParkAsker&) = delete;

    void request_park() noexcept {
        ask_.handed_over();
        ask_.ask(PrefetchRelease::Source);
    }

    [[nodiscard]] bool park_acked() const noexcept { return !wires_.opened() || ask_.released(); }

private:
    const PrefetchWires& wires_;
    PrefetchLatch::Asker ask_;
};

}
