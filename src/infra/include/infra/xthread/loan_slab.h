// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/seat.h"
#include "infra/xthread/loan_channel.h"
#include "infra/xthread/pool_slot.h"

namespace mister::infra::xthread {

template <class Slot, std::size_t N, SeatTag OwnerSeat, SeatTag WorkerSeat, class Store>
class LoanSlab {
    TASTY_SEAT_MEDIATOR(Any, Any);

public:
    using Channel = LoanChannel<Slot, N, OwnerSeat, WorkerSeat>;

    LoanSlab() noexcept = default;
    LoanSlab(const LoanSlab&) = delete;
    LoanSlab& operator=(const LoanSlab&) = delete;

    [[nodiscard]] Ex<void> reserve(std::size_t slots, ByteCount stripe_bytes) noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanSlab::reserve off the owner seat");
        return store_.reserve(slots, stripe_bytes.size());
    }

    void release() noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanSlab::release off the owner seat");
        store_.release();
    }

    [[nodiscard]] std::span<std::byte> bytes(typename Channel::Loan& hand) noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanSlab: a Loan's bytes off the owner seat");
        if (!hand)
            return {};
        return store_.stripe(hand.slot());
    }

    [[nodiscard]] std::span<const std::byte> bytes(
        const typename Channel::Job& hand
    ) const noexcept {
        seat_assert<WorkerSeat>(ERR_SITE(), "LoanSlab: a Job's bytes off the worker seat");
        if (!hand)
            return {};
        return store_.stripe(hand.slot());
    }

    [[nodiscard]] ByteCount stripe_bytes() const noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanSlab::stripe_bytes off the owner seat");
        return ByteCount{store_.slot_bytes()};
    }

    [[nodiscard]] ByteCount mapped_bytes() const noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanSlab::mapped_bytes off the owner seat");
        return ByteCount{store_.bytes()};
    }

private:
    Store store_{};
};

}
