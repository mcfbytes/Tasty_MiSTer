// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>

#include "os/clock.h"
#include "os/raw_monotonic_clock.h"

namespace mister::os {

void sleep_for(std::chrono::nanoseconds d) noexcept;

void sleep_until(MonoInstant at) noexcept;

class IDelay {
public:
    virtual ~IDelay() = default;

    virtual void sleep_for(std::chrono::microseconds d) const = 0;

    virtual void sleep_until(RawMonotonicClock::time_point at) const = 0;

protected:
    IDelay() = default;
    IDelay(const IDelay&) = default;
    IDelay& operator=(const IDelay&) = default;
};

}
