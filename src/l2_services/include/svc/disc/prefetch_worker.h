// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <memory>

#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/disc/chd_geometry.h"
#include "svc/disc/chd_source.h"
#include "svc/disc/prefetch_wires.h"

namespace mister::svc::disc {

class PrefetchWorker {
    TASTY_SEAT_RESIDENT(Prefetch);

public:
    explicit PrefetchWorker(PrefetchWires& wires) noexcept
        : wires_(wires),
          park_(wires.latch.worker()),
          hunks_(wires.hunks.worker()),
          media_(wires.media.worker()) {}

    PrefetchWorker(const PrefetchWorker&) = delete;
    PrefetchWorker& operator=(const PrefetchWorker&) = delete;

    void serve() noexcept;

    [[nodiscard]] bool idle() const noexcept;

    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept { return rest_ms_; }

    void release() noexcept;

    void park_now() noexcept;

    [[nodiscard]] bool holds_slot_for_test() const noexcept { return static_cast<bool>(held_); }

private:
    [[nodiscard]] bool sprinting_() const noexcept {
        return (next_ - tracking_) < kPrefetchMinHunks;
    }

    void rest_(infra::ParkTimeout ms, HunkIndex want, bool watch_free) noexcept;

    void record_parked_rest_() noexcept;
    void release_media_() noexcept;

    void return_lent_(std::size_t lent) noexcept;

    void take_attaches_() noexcept;

    PrefetchWires& wires_;
    PrefetchLatch::Worker park_;
    PrefetchWires::Hunks::Worker hunks_;
    PrefetchWires::Media::Worker media_;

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

    PrefetchWires::Hunks::Job held_{};
};

}
