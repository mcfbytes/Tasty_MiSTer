// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <memory>
#include <span>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/release_gen.h"
#include "svc/disc/chd_geometry.h"
#include "svc/disc/chd_source.h"
#include "svc/disc/prefetch_wires.h"
#include "svc/disc/chd_media.h"

namespace mister::svc::disc {

class ChdPrefetch {
    TASTY_SEAT_RESIDENT(Io);

public:
    explicit ChdPrefetch(PrefetchWires& wires) noexcept
        : wires_(wires),
          hunks_(wires.hunks.owner()),
          media_(wires.media.owner()) {}

    ChdPrefetch(const ChdPrefetch&) = delete;
    ChdPrefetch& operator=(const ChdPrefetch&) = delete;

    [[nodiscard]] bool settle_park() noexcept;

    [[nodiscard]] Ex<void> attach(std::unique_ptr<IChdSource> src, ChdGeometry geo) noexcept;

    [[nodiscard]] bool attached() const noexcept { return depth_ != HunkCount{}; }

    [[nodiscard]] HunkCount depth() const noexcept { return depth_; }

    [[nodiscard]] std::span<const std::byte> take(HunkIndex hunk) noexcept;

    void note_miss() noexcept { wires_.misses.add(); }

    [[nodiscard]] PrefetchWires::Hunks::Census hunk_census_for_test() const noexcept {
        return hunks_.census();
    }

    [[nodiscard]] PrefetchWires::Media::Census media_census_for_test() const noexcept {
        return media_.census();
    }

private:
    void reset_consumer_() noexcept;

    [[nodiscard]] bool all_home_() const noexcept;

    void give_back_(PrefetchWires::Hunks::Loan hand) noexcept;

    [[nodiscard]] bool owner_sees_parked_() noexcept;
    void reap_handovers_() noexcept;

    [[nodiscard]] Ex<void> hand_over_(ChdMedia&& media) noexcept;
    std::size_t evict_(HunkIndex current) noexcept;

    PrefetchWires& wires_;
    PrefetchWires::Hunks::Owner hunks_;
    PrefetchWires::Media::Owner media_;

    PrefetchWires::Hunks::Loan resident_[kPrefetchMaxDepth]{};

    HunkIndex resident_hunk_[kPrefetchMaxDepth]{};
    std::size_t resident_count_ = 0;
    HunkIndex want_{HunkIndex::none()};

    bool handover_out_ = false;

    bool poisoned_ = false;

    HunkCount depth_{};
    std::size_t hunk_extent_{};

    xthread::ReleaseGen lent_under_{};
};

}
