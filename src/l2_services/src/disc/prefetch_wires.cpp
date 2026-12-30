// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/disc/prefetch_wires.h"

#include <new>

#include "infra/prelude.h"

namespace mister::svc::disc {

PrefetchWires::PrefetchWires(xthread::WakeRef<SeatTag::Prefetch> worker_wake) noexcept
    : wake(worker_wake),
      latch(worker_wake.flag()),
      hunks(worker_wake, xthread::Polled{}),
      media(worker_wake, xthread::Polled{}) {}

Ex<void> PrefetchWires::open() {
    if (slab_ == nullptr) {

        slab_.reset(new (std::nothrow) std::byte[kPrefetchBudgetBytes]);
        if (slab_ == nullptr)
            return std::unexpected(Error{Errc::os, ERR_SITE(), 0});
    }
    if (opened())
        return {};
    return wake.flag().open_fd();
}

std::span<std::byte> PrefetchWires::hunk_to_fill(
    const Hunks::Job& hand,
    xthread::SlotStride stride
) noexcept {
    return hand.slot().subspan_of(std::span<std::byte>(slab_.get(), kPrefetchBudgetBytes), stride);
}

std::span<const std::byte> PrefetchWires::hunk_to_read(
    const Hunks::Loan& hand,
    xthread::SlotStride stride
) const noexcept {
    return hand.slot().subspan_of(
        std::span<const std::byte>(slab_.get(), kPrefetchBudgetBytes),
        stride
    );
}

PrefetchState PrefetchWires::state() const noexcept {
    if (!opened())
        return PrefetchState::Closed;
    return parked.load(std::memory_order_acquire) ? PrefetchState::Parked : PrefetchState::Running;
}

PrefetchCounters PrefetchWires::counters() const noexcept {
    PrefetchCounters c;
    c.hits = infra::Tally{hits.get()};
    c.misses = infra::Tally{misses.get()};
    c.decodes = infra::Tally{decodes.get()};
    c.seeks = infra::Tally{seeks.get()};

    c.drops = infra::Tally{hunks.breaches()}.sum(infra::Tally{media.breaches()});
    c.errors = infra::Tally{errors.get()};
    c.state = state();
    c.decode_us = decode_us.get();
    c.evictions = infra::Tally{evictions.get()};
    return c;
}

}
