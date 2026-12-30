// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "app/pcm/pcm_command.h"
#include "app/pcm/pcm_media.h"
#include "cores/pcm_feed_state.h"
#include "cores/pcm_ring.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/inbox.h"
#include "infra/xthread/loan_channel.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/release_latch.h"
#include "infra/xthread/telemetry.h"

namespace mister::app::pcm {

inline constexpr std::size_t kPcmCommandDepth = 8;
static_assert(
    (kPcmCommandDepth & (kPcmCommandDepth - 1)) == 0,
    "xthread::SpscRing requires a power-of-two capacity"
);

inline constexpr std::size_t kPcmMediaLeases = 4;
static_assert(kPcmMediaLeases < kPcmCommandDepth);

enum class PcmRelease : std::uint8_t { Source, Media };
using PcmLatch = xthread::BasicReleaseLatch<PcmRelease>;

using PcmCommands = xthread::
    Inbox<PcmCommand, kPcmCommandDepth, xthread::EventFdKick, SeatTag::RT, SeatTag::Pcm>;

struct PcmFeedWires {
    TASTY_SEAT_EXEMPT(boot);

    using Media = xthread::LoanChannel<PcmMedia, kPcmMediaLeases, SeatTag::RT, SeatTag::Pcm>;

    explicit PcmFeedWires(xthread::WakeRef<SeatTag::Pcm> wake) noexcept : latch(wake.flag()) {}

    PcmFeedWires(const PcmFeedWires&) = delete;
    PcmFeedWires& operator=(const PcmFeedWires&) = delete;

    [[nodiscard]] bool worker_parked() const noexcept {
        return parked.load(std::memory_order_acquire);
    }

    xthread::Telemetry<cores::PcmRingPoint, SeatTag::RT> read_point{};
    xthread::Telemetry<cores::PcmFeedState, SeatTag::Pcm> state{};
    PcmLatch latch;

    Media media{xthread::Polled{}};

    std::atomic<bool> parked{true};
    xthread::Counter wakes{}, drops{}, discards{}, refused_markers{};
    xthread::Counter passes{}, misrouted{};
};

}
