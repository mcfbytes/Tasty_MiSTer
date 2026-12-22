// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/staged_run.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/clock.h"

namespace mister::cores {

class IStagedCopy {
public:
    virtual ~IStagedCopy() = default;

    [[nodiscard]] virtual Ex<void> post(
        const StagedRun& run,
        os::RawMonotonicClock::time_point now
    ) = 0;

    [[nodiscard]] virtual Ex<bool> poll(os::RawMonotonicClock::time_point now) = 0;

protected:
    IStagedCopy() = default;
    IStagedCopy(const IStagedCopy&) = default;
    IStagedCopy& operator=(const IStagedCopy&) = default;
};

}
