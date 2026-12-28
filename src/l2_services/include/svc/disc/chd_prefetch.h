// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

#include "infra/xthread/counter.h"
#include "infra/error.h"
#include "infra/park_timeout.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/pool_slot.h"
#include "infra/niche.h"
#include "infra/xthread/release_latch.h"
#include "infra/prelude.h"
#include "infra/xthread/rt_stats.h"
#include "infra/xthread/loan_channel.h"
#include "infra/xthread/spsc_ring.h"
#include "infra/xthread/wake_flag.h"
#include "svc/disc/chd_geometry.h"
#include "svc/disc/chd_source.h"
#include "infra/seat.h"
#include "infra/tally.h"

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

struct ChdMedia {
    TASTY_SEAT_MEDIATOR(Any, Any);

    static constexpr bool kResetOnReap = true;
    std::unique_ptr<IChdSource> src{};

    ChdGeometry geo{};
    HunkCount forward_span{};

    xthread::ReleaseGen stamp{};
};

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

class ChdPrefetch {
    using Chan = xthread::
        LoanChannel<PrefetchSlot, kPrefetchMaxDepth, SeatTag::Io, SeatTag::Prefetch>;

    using Media = xthread::LoanChannel<ChdMedia, kChdMediaLeases, SeatTag::Io, SeatTag::Prefetch>;

    TASTY_SEAT_MEDIATOR(Prefetch, Io);

public:
    ChdPrefetch() = default;

    explicit ChdPrefetch(xthread::WakeRef<SeatTag::Prefetch> wake) noexcept : wake_(&wake.flag()) {}

    ~ChdPrefetch() = default;

    ChdPrefetch(const ChdPrefetch&) = delete;
    ChdPrefetch& operator=(const ChdPrefetch&) = delete;
    ChdPrefetch(ChdPrefetch&&) = delete;
    ChdPrefetch& operator=(ChdPrefetch&&) = delete;

    [[nodiscard]] Ex<void> open();

    [[nodiscard]] bool opened() const noexcept { return wake_->fd() >= 0; }

    [[nodiscard]] xthread::WakeRef<SeatTag::Prefetch> wake() noexcept { return *wake_; }

    void serve() noexcept;

    [[nodiscard]] bool idle() const noexcept;

    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept { return rest_ms_; }

    void release() noexcept;

    void park_now() noexcept;

    void request_park() noexcept;

    [[nodiscard]] bool park_acked() noexcept;

    [[nodiscard]] bool settle_park() noexcept;

    [[nodiscard]] Ex<void> attach(std::unique_ptr<IChdSource> src, ChdGeometry geo) noexcept;

    bool parked() const noexcept { return parked_.load(std::memory_order_acquire); }

    bool attached() const noexcept { return depth_ != HunkCount{}; }

    HunkCount depth() const noexcept { return depth_; }

    [[nodiscard]] std::span<const std::byte> take(HunkIndex hunk) noexcept;

    void note_miss() noexcept { misses_.add(); }

    [[nodiscard]] PrefetchState state() const noexcept;
    [[nodiscard]] PrefetchCounters counters() const noexcept;

    [[nodiscard]] bool holds_slot_for_test() const noexcept { return static_cast<bool>(held_); }

    [[nodiscard]] std::size_t slot_census_for_test() const noexcept {
        return chan_.census().total();
    }

    [[nodiscard]] Media::Census media_census_for_test() const noexcept { return media_.census(); }

private:
    [[nodiscard]] bool sprinting_() const noexcept {
        return (next_ - tracking_) < kPrefetchMinHunks;
    }

    void reset_consumer_() noexcept;

    [[nodiscard]] bool owner_sees_parked_() noexcept;
    void reap_handovers_() noexcept;

    void rest_(infra::ParkTimeout ms, HunkIndex want, bool watch_free) noexcept;
    void release_media_() noexcept;

    void take_attaches_() noexcept;

    [[nodiscard]] Ex<void> hand_over_(ChdMedia&& media) noexcept;
    void kick_worker_() noexcept;
    std::size_t evict_(HunkIndex current) noexcept;

    [[nodiscard]] std::span<std::byte> slot_bytes_(xthread::PoolSlot slot) const noexcept;

    xthread::WakeFlag owned_wake_{};
    xthread::WakeFlag* wake_ = &owned_wake_;

    PrefetchLatch latch_{*wake_};

    Chan chan_{*wake_, xthread::Polled{}};

    Media media_{*wake_, xthread::Polled{}};
    std::atomic<HunkIndex> want_hunk_{HunkIndex::none()};

    std::atomic<bool> parked_{true};

    xthread::Counter hits_, misses_, decodes_, decode_us_, evictions_, seeks_, errors_;

    PrefetchLatch::Ticket ticket_{};

    std::unique_ptr<IChdSource> src_{};
    ChdGeometry geo_{};
    HunkCount forward_span_{};
    HunkIndex next_{};
    HunkIndex tracking_{HunkIndex::none()};
    bool disabled_ = false;

    bool rests_ = false;
    bool rest_parked_ = false;
    bool watch_free_ = false;
    infra::ParkTimeout rest_ms_ = infra::kNoWait;
    HunkIndex want_seen_{HunkIndex::none()};

    Chan::Job held_{};

    std::unique_ptr<std::byte[]> slab_{};
    std::size_t hunk_extent_{};

    HunkCount depth_{};

    Chan::Loan resident_[kPrefetchMaxDepth]{};

    HunkIndex resident_hunk_[kPrefetchMaxDepth]{};
    std::size_t resident_count_ = 0;
    HunkIndex want_{HunkIndex::none()};

    bool handover_out_ = false;

    bool poisoned_ = false;
};

}
