// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::infra::xthread {

template <SeatTag Sender, SeatTag Worker>
class DoneMarks {
    TASTY_SEAT_MEDIATOR(Any, Any);
    static_assert(
        Sender != SeatTag::Unbound && Worker != SeatTag::Unbound,
        "both seats are named: each word has one writer"
    );
    static_assert(Sender != Worker, "a crossing needs two seats");
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free);

public:
    void sent() noexcept {
        seat_assert<Sender>(ERR_SITE(), "DoneMarks::sent off its sender seat");
        bump_(sent_);
    }

    void done() noexcept {
        seat_assert<Worker>(ERR_SITE(), "DoneMarks::done off its worker seat");
        bump_(done_);
    }

    [[nodiscard]] bool settled() const noexcept {
        const std::uint32_t done = done_.load(std::memory_order_acquire);
        const std::uint32_t sent = sent_.load(std::memory_order_acquire);
        return done == sent;
    }

private:
    static void bump_(std::atomic<std::uint32_t>& word) noexcept {
        word.store(word.load(std::memory_order_relaxed) + 1, std::memory_order_release);
    }

    std::atomic<std::uint32_t> sent_{0};
    std::atomic<std::uint32_t> done_{0};
};

}
