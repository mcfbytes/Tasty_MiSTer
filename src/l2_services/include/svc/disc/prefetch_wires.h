// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

#include "infra/error.h"
#include "infra/niche.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/loan_channel.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/release_latch.h"
#include "infra/xthread/slot_stride.h"
#include "proto/types.h"
#include "svc/disc/chd_geometry.h"
#include "svc/disc/chd_media.h"
#include "svc/disc/chd_source.h"

namespace mister::svc::disc {

struct PrefetchSlot {
    TASTY_SEAT_MEDIATOR(Any, Any);
    infra::Niche<HunkIndex> hunk{};
};

static_assert(sizeof(PrefetchSlot) == 4, "item: the slot names a hunk; the INDEX names the buffer");

inline constexpr HunkCount kPrefetchMinHunks{8};
inline constexpr HunkCount kPrefetchMaxHunks{64};

inline constexpr std::size_t kPrefetchMinDepth = kPrefetchMinHunks.v;
inline constexpr std::size_t kPrefetchMaxDepth = kPrefetchMaxHunks.v;
inline constexpr std::size_t kPrefetchBudgetBytes = 16u * 1024u * 1024u;

inline constexpr HunkCount kPrefetchLookBehind{16};
inline constexpr HunkCount kPrefetchForwardSpan{16};

inline constexpr HunkCount kPrefetchRingFloorHunks = kPrefetchLookBehind + kPrefetchForwardSpan;
inline constexpr HunkCount kOneHunk{1};

inline constexpr infra::ParkTimeout kPrefetchTopUpMs{40};

static_assert(
    (kPrefetchMaxDepth & (kPrefetchMaxDepth - 1)) == 0,
    "xthread::SpscRing requires a power-of-two capacity"
);
static_assert(kPrefetchMinDepth <= kPrefetchMaxDepth, "the floor cannot exceed the ceiling");
static_assert(
    kPrefetchForwardSpan >= kPrefetchMinHunks,
    "the speculation budget cannot be tighter than the SPRINT floor, or the sprint "
    "goes idle before it satisfies the three measured floors item pins it to"
);
static_assert(
    kPrefetchRingFloorHunks <= kPrefetchMaxHunks,
    "both budgets are carved out of the ring at its widest"
);
static_assert(
    kPrefetchLookBehind < kPrefetchRingFloorHunks,
    "the look-behind is carved OUT of the ring at every derivable depth: it cannot "
    "consume the whole thing even at the floor, or the producer has no runway at all"
);

constexpr std::optional<HunkCount> derive_depth(
    std::size_t budget,
    proto::FileSize hunk_bytes
) noexcept {
    if (hunk_bytes.empty())
        return std::nullopt;
    const HunkCount derived = HunkCount::of_slots(
        static_cast<std::size_t>(proto::FileSize{budget}.whole_records(hunk_bytes))
    );
    if (derived < kPrefetchRingFloorHunks)
        return std::nullopt;
    return derived < kPrefetchMaxHunks ? derived : kPrefetchMaxHunks;
}

static_assert(
    kPrefetchRingFloorHunks - kPrefetchLookBehind >= kOneHunk,
    "at the floor: the producer must keep at least one hunk of runway"
);
static_assert(
    kPrefetchRingFloorHunks <= kPrefetchMaxHunks,
    "the floor cannot exceed the ring's compile-time capacity"
);
static_assert(
    kPrefetchMaxHunks - kPrefetchLookBehind >= kPrefetchRingFloorHunks - kPrefetchLookBehind,
    "at the ceiling: the forward span is monotone non-decreasing in depth"
);

inline constexpr std::size_t kChdMediaLeases = 2;

enum class PrefetchState : std::uint32_t {
    Closed,
    Parked,
    Running,
};

enum class PrefetchRelease : std::uint8_t { Source };

using PrefetchLatch = xthread::BasicReleaseLatch<PrefetchRelease>;

struct PrefetchCounters {
    infra::Tally hits{};
    infra::Tally misses{};
    infra::Tally decodes{};
    infra::Tally seeks{};
    infra::Tally drops{};
    infra::Tally errors{};
    PrefetchState state = PrefetchState::Closed;

    std::uint32_t decode_us = 0;
    infra::Tally evictions{};
};

struct PrefetchWires {
    TASTY_SEAT_EXEMPT(boot);
    using Hunks = xthread::
        LoanChannel<PrefetchSlot, kPrefetchMaxDepth, SeatTag::Io, SeatTag::Prefetch>;

    using Media = xthread::LoanChannel<ChdMedia, kChdMediaLeases, SeatTag::Io, SeatTag::Prefetch>;

    explicit PrefetchWires(xthread::WakeRef<SeatTag::Prefetch> worker_wake) noexcept;
    PrefetchWires(const PrefetchWires&) = delete;
    PrefetchWires& operator=(const PrefetchWires&) = delete;

    [[nodiscard]] Ex<void> open();

    [[nodiscard]] bool opened() const noexcept { return slab_ != nullptr && wake.flag().fd() >= 0; }

    [[nodiscard]] PrefetchState state() const noexcept;
    [[nodiscard]] PrefetchCounters counters() const noexcept;

    [[nodiscard]] std::span<std::byte> hunk_to_fill(
        const Hunks::Job& hand,
        xthread::SlotStride stride
    ) noexcept;
    [[nodiscard]] std::span<const std::byte> hunk_to_read(
        const Hunks::Loan& hand,
        xthread::SlotStride stride
    ) const noexcept;

    xthread::WakeRef<SeatTag::Prefetch> wake;
    PrefetchLatch latch;

    Hunks hunks;

    Media media;
    std::atomic<HunkIndex> want_hunk{HunkIndex::none()};

    std::atomic<bool> parked{true};
    xthread::Counter hits{}, misses{}, evictions{};
    xthread::Counter decodes{}, decode_us{}, seeks{}, errors{};

private:
    std::unique_ptr<std::byte[]> slab_{};
};

}
