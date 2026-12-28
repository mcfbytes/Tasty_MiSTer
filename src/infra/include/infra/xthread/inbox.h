// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "infra/opt_ref.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/polled.h"
#include "infra/seat.h"
#include "infra/xthread/spsc_ring.h"
#include "infra/xthread/wake_flag.h"

namespace mister::infra::xthread {

template <
    class T,
    std::size_t N,
    KickPolicy Kick = EventFdKick,
    SeatTag ProducerSeat = SeatTag::Unbound,
    SeatTag ConsumerSeat = SeatTag::Unbound>
class Inbox {
    TASTY_SEAT_MEDIATOR(Any, Any);
    static_assert(
        ProducerSeat == SeatTag::Unbound
            || ConsumerSeat == SeatTag::Unbound
            || ProducerSeat != ConsumerSeat,
        "an Inbox carries work between two seats"
    );

public:
    explicit Inbox(BasicWakeFlag<Kick>& wake) noexcept : wake_(wake) {}

    explicit Inbox(WakeRef<ConsumerSeat> wake) noexcept
        requires(std::same_as<Kick, EventFdKick> && ConsumerSeat != SeatTag::Unbound)
        : wake_(wake.flag()) {}

    explicit Inbox(Polled) noexcept {}

    Inbox(const Inbox&) = delete;
    Inbox& operator=(const Inbox&) = delete;
    Inbox(Inbox&&) = delete;
    Inbox& operator=(Inbox&&) = delete;

    [[nodiscard]] bool push(const T& v) noexcept {
        seat_assert<ProducerSeat>(ERR_SITE(), "Inbox::push off its producer seat");
        if (!ring_.push(v))
            return false;
        if (wake_)
            wake_->kick_if_armed();
        return true;
    }

    template <std::size_t M>
    [[nodiscard]] bool push_all(const std::array<T, M>& batch) noexcept {
        static_assert(M <= N, "a batch larger than the ring never lands");
        seat_assert<ProducerSeat>(ERR_SITE(), "Inbox::push_all off its producer seat");
        if (M > N - size())
            return false;
        for (const T& v : batch)
            (void)ring_.push(v);
        kick_if_armed();
        return true;
    }

    void kick_if_armed() noexcept {
        seat_assert<ProducerSeat>(ERR_SITE(), "Inbox::kick_if_armed off its producer seat");
        if (wake_)
            wake_->kick_if_armed();
    }

    void kick() noexcept {
        seat_assert<ProducerSeat>(ERR_SITE(), "Inbox::kick off its producer seat");
        if (wake_)
            wake_->kick();
    }

    [[nodiscard]] std::optional<T> pop() noexcept {
        seat_assert<ConsumerSeat>(ERR_SITE(), "Inbox::pop off its consumer seat");
        return ring_.pop();
    }

    [[nodiscard]] bool empty() const noexcept { return ring_.size() == 0; }

    [[nodiscard]] std::size_t size() const noexcept { return ring_.size(); }

    [[nodiscard]] std::uint32_t pushed() const noexcept { return ring_.pushed(); }

    [[nodiscard]] std::uint32_t popped() const noexcept { return ring_.popped(); }

private:
    infra::OptRef<BasicWakeFlag<Kick>> wake_{};
    SpscRing<T, N> ring_{};
};

}
