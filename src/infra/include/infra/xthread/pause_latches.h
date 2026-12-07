// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <ranges>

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
              PauseLatch(w.ui, infra::OptRef<Wake>{w.asker}),
              PauseLatch(w.input, infra::OptRef<Wake>{w.asker}),
              PauseLatch(w.io, infra::OptRef<Wake>{w.asker}),
              PauseLatch(w.nic, infra::OptRef<Wake>{w.asker}),
              PauseLatch(w.pcm, infra::OptRef<Wake>{w.asker}),
              PauseLatch(w.prefetch, infra::OptRef<Wake>{w.asker}),
              PauseLatch(w.launcher, infra::OptRef<Wake>{w.asker})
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
        for (auto&& [tag, latch] : std::views::zip(kSeats, latches_))
            if (tag == seat)
                return infra::OptRef<PauseLatch>{latch};
        return {};
    }

private:
    std::array<PauseLatch, kSeats.size()> latches_;
};

static_assert(
    PauseLatches::kSeats.size() == 7,
    "PauseLatches::Wakes and its ctor list seven seats"
);
static_assert(
    PauseLatches::kSeats[0] == SeatTag::Ui
        && PauseLatches::kSeats[1] == SeatTag::Input
        && PauseLatches::kSeats[2] == SeatTag::Io
        && PauseLatches::kSeats[3] == SeatTag::Nic
        && PauseLatches::kSeats[4] == SeatTag::Pcm
        && PauseLatches::kSeats[5] == SeatTag::Prefetch
        && PauseLatches::kSeats[6] == SeatTag::Launcher,
    "the constructor builds the latches in kSeats order"
);

}
