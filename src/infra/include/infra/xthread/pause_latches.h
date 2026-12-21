// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/xthread/pause_latch.h"
#include "infra/xthread/wake_flag.h"

namespace mister::infra::xthread {

class PauseLatches {
    TASTY_SEAT_EXEMPT(boot);

public:
    using Wake = BasicWakeFlag<EventFdKick>;

    inline static constexpr std::array kSeats{
        SeatTag::Ui,
        SeatTag::Input,
        SeatTag::Io,
        SeatTag::Nic,
        SeatTag::Pcm,
        SeatTag::Prefetch,
        SeatTag::Launcher
    };

    struct Wakes {
        Wake& ui;
        Wake& input;
        Wake& io;
        Wake& nic;
        Wake& pcm;
        Wake& prefetch;
        Wake& launcher;
        Wake& asker;
    };

    explicit PauseLatches(const Wakes& w) noexcept
        : latches_{
              {{SeatTag::Ui, PauseLatch(w.ui, infra::OptRef<Wake>{w.asker})},
               {SeatTag::Input, PauseLatch(w.input, infra::OptRef<Wake>{w.asker})},
               {SeatTag::Io, PauseLatch(w.io, infra::OptRef<Wake>{w.asker})},
               {SeatTag::Nic, PauseLatch(w.nic, infra::OptRef<Wake>{w.asker})},
               {SeatTag::Pcm, PauseLatch(w.pcm, infra::OptRef<Wake>{w.asker})},
               {SeatTag::Prefetch, PauseLatch(w.prefetch, infra::OptRef<Wake>{w.asker})},
               {SeatTag::Launcher, PauseLatch(w.launcher, infra::OptRef<Wake>{w.asker})}}
          } {}

    PauseLatches(const PauseLatches&) = delete;
    PauseLatches& operator=(const PauseLatches&) = delete;
    PauseLatches(PauseLatches&&) = delete;
    PauseLatches& operator=(PauseLatches&&) = delete;

    [[nodiscard]] PauseLatch& ui() noexcept { return find(SeatTag::Ui).value(); }

    [[nodiscard]] PauseLatch& input() noexcept { return find(SeatTag::Input).value(); }

    [[nodiscard]] PauseLatch& io() noexcept { return find(SeatTag::Io).value(); }

    [[nodiscard]] PauseLatch& nic() noexcept { return find(SeatTag::Nic).value(); }

    [[nodiscard]] PauseLatch& pcm() noexcept { return find(SeatTag::Pcm).value(); }

    [[nodiscard]] PauseLatch& prefetch() noexcept { return find(SeatTag::Prefetch).value(); }

    [[nodiscard]] PauseLatch& launcher() noexcept { return find(SeatTag::Launcher).value(); }

    [[nodiscard]] infra::OptRef<PauseLatch> find(SeatTag seat) noexcept {
        for (SeatLatch& row : latches_)
            if (row.seat == seat)
                return infra::OptRef<PauseLatch>{row.latch};
        return {};
    }

private:
    struct SeatLatch {
        SeatTag seat;
        PauseLatch latch;
    };

    std::array<SeatLatch, kSeats.size()> latches_;
};

static_assert(
    PauseLatches::kSeats.size() == 7,
    "PauseLatches::Wakes and its ctor list seven seats"
);

}
