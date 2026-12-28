// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <functional>
#include <vector>

#include "os/delay.h"
#include "os/raw_monotonic_clock.h"

namespace mister::testing {

class RecordingDelay final : public os::IDelay {
public:
    void sleep_for(std::chrono::microseconds d) const override {
        sleeps.push_back(d);
        if (tap)
            tap(d);
    }

    void sleep_until(os::RawMonotonicClock::time_point at) const override { points.push_back(at); }

    [[nodiscard]] std::chrono::microseconds total() const {
        std::chrono::microseconds sum{};
        for (const auto d : sleeps)
            sum += d;
        return sum;
    }

    mutable std::vector<std::chrono::microseconds> sleeps;
    mutable std::vector<os::RawMonotonicClock::time_point> points;
    std::function<void(std::chrono::microseconds)> tap;
};

}
