// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "hal/thread_map.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "os/kernel_tid.h"
#include "rt_evidence.h"
#include "rt_setup.h"

namespace mister::fw {

struct RtOutcome {
    std::optional<Error> failure{};
};

struct SeatOutcomes {
    TASTY_SEAT_EXEMPT(boot);

    xthread::Telemetry<RtOutcome, SeatTag::RT> rt_exit{};

    xthread::Telemetry<RtEvidence, SeatTag::Main> evidence{};

    [[nodiscard]] bool rt_exited() const noexcept { return rt_exit.generation().held(); }

    [[nodiscard]] Ex<void> rt_result() const noexcept {
        const auto outcome = rt_exit.sample();
        if (outcome && outcome.value.failure)
            return std::unexpected(*outcome.value.failure);
        return {};
    }
};

}
