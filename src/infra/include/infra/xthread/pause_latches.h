// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/xthread/park_wake.h"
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
        WakeRef<SeatTag::Ui> ui;
        WakeRef<SeatTag::Input> input;
        WakeRef<SeatTag::Io> io;
        WakeRef<SeatTag::Nic> nic;
        WakeRef<SeatTag::Pcm> pcm;
        WakeRef<SeatTag::Prefetch> prefetch;
        WakeRef<SeatTag::Launcher> launcher;
        WakeRef<SeatTag::Main> asker;
    };

    explicit PauseLatches(const Wakes& w) noexcept
        : latches_{
              {{SeatTag::Ui, PauseLatch(w.ui.flag(), infra::OptRef<Wake>{w.asker.flag()})},
               {SeatTag::Input, PauseLatch(w.input.flag(), infra::OptRef<Wake>{w.asker.flag()})},
               {SeatTag::Io, PauseLatch(w.io.flag(), infra::OptRef<Wake>{w.asker.flag()})},
               {SeatTag::Nic, PauseLatch(w.nic.flag(), infra::OptRef<Wake>{w.asker.flag()})},
               {SeatTag::Pcm, PauseLatch(w.pcm.flag(), infra::OptRef<Wake>{w.asker.flag()})},
               {SeatTag::Prefetch,
                PauseLatch(w.prefetch.flag(), infra::OptRef<Wake>{w.asker.flag()})},
               {SeatTag::Launcher,
                PauseLatch(w.launcher.flag(), infra::OptRef<Wake>{w.asker.flag()})}}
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
