// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <random>

#include "infra/seat.h"
#include "os/deadline.h"
#include "os/raw_monotonic_clock.h"
#include "proto/osd_surface.h"
#include "ui/osd_backdrop.h"

namespace mister::ui {

class StarField {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Time = os::RawMonotonicClock::time_point;

    static constexpr std::size_t kStars = 64;

    static constexpr std::chrono::microseconds kRowSent{857};
    static constexpr std::chrono::microseconds kStep = proto::OsdSurface::kPageRows.size()
        * kRowSent;

    void open(Time now) noexcept;

    [[nodiscard]] bool tick(Time now) noexcept;
    void plot(OsdBackdrop& out) const noexcept;

private:
    class Dice {
    public:
        Dice() = default;
        explicit Dice(Time seed) noexcept;
        [[nodiscard]] std::uint32_t below(std::uint32_t sides) noexcept;

    private:
        std::minstd_rand engine_{};
    };

    class Star {
    public:
        [[nodiscard]] static Star scattered(Dice& dice) noexcept;

        void step(Dice& dice) noexcept;
        [[nodiscard]] OsdBackdrop::Pixel at() const noexcept;

    private:
        std::uint32_t across_ = 0;
        std::uint32_t line_ = 0;
        std::uint32_t pace_ = 0;
    };

    void step_() noexcept;

    Dice dice_{};
    std::array<Star, kStars> stars_{};
    os::Deadline due_{os::Deadline::immediate()};
};

}
