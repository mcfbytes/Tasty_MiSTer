// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

#include "infra/error.h"
#include "infra/mint_guard.h"
#include "infra/opt_ref.h"
#include "infra/tally.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/pool_slot.h"
#include "infra/seat.h"
#include "infra/xthread/slot_pool.h"
#include "infra/xthread/spsc_ring.h"
#include "infra/xthread/wake_flag.h"

namespace mister::infra::xthread {

template <SeatTag S>
concept SeatMayBlock = (S != SeatTag::RT);

template <class Slot>
concept ResetsOnReap = requires { requires Slot::kResetOnReap; };

template <class Slot, std::size_t N, SeatTag OwnerSeat, SeatTag WorkerSeat>
class LoanChannel {
    TASTY_SEAT_MEDIATOR(Any, Any);
    static_assert(
        OwnerSeat != SeatTag::Unbound && WorkerSeat != SeatTag::Unbound,
        "both seats are named: an Unbound side would silently opt out of the "
        "requires-clause that keeps T-RT from sleeping on this object"
    );
    static_assert(OwnerSeat != WorkerSeat, "a crossing needs two seats");
    static_assert(N > 0 && N <= 128, "a handoff carries a PoolSlot, one byte wide");
    static_assert((N & (N - 1)) == 0, "SpscRing requires a power-of-two capacity");
    static_assert(
        std::is_trivially_copyable_v<Slot> || ResetsOnReap<Slot>,
        "a slot is recycled IN PLACE and never destroyed between uses: a slot that "
        "owns a member declares `static constexpr bool kResetOnReap = true;`, so the "
        "owner seat releases it on every return to the pool, never at teardown"
    );

    using Pool = SlotPool<Slot, N, OwnerSeat>;
    using Lease = typename Pool::Lease;

public:
    struct Handoff {
        PoolSlot slot{};
        bool done = false;
    };

    static_assert(std::is_trivially_copyable_v<Handoff> && sizeof(Handoff) == 2);

    struct Census {
        std::uint8_t idle = 0, held_by_owner = 0, outbound = 0, held_by_worker = 0, inbound = 0;
        std::uint8_t live = 0;
        infra::Tally breaches{};

        [[nodiscard]] constexpr std::size_t total() const noexcept {
            return std::size_t(idle) + held_by_owner + outbound + held_by_worker + inbound;
        }

        [[nodiscard]] constexpr bool intact() const noexcept {
            return breaches == infra::Tally{} && total() == live;
        }
    };

    class Loan {
        TASTY_SEAT_EXEMPT(component);

    public:
        Loan() noexcept = default;

        Loan(Loan&& o) noexcept
            : ch_(std::exchange(o.ch_, nullptr)),
              lease_(std::move(o.lease_)),
              done_(o.done_) {}

        Loan& operator=(Loan&& o) noexcept {
            if (this != &o) {
                drop_();
                ch_ = std::exchange(o.ch_, nullptr);
                lease_ = std::move(o.lease_);
                done_ = o.done_;
            }
            return *this;
        }

        Loan(const Loan&) = delete;
        Loan& operator=(const Loan&) = delete;

        ~Loan() { drop_(); }

        [[nodiscard]] explicit operator bool() const noexcept { return lease_ != nullptr; }

        [[nodiscard]] Slot* get() const noexcept { return lease_.get(); }

        [[nodiscard]] Slot& operator*() const noexcept { return *checked_(); }

        [[nodiscard]] Slot* operator->() const noexcept { return checked_(); }

        [[nodiscard]] bool completed() const noexcept { return done_; }

        [[nodiscard]] PoolSlot slot() const noexcept {
            (void)checked_();
            return lease_ == nullptr ? PoolSlot{} : ch_->index_of(*this).value_or(PoolSlot{});
        }

    private:
        friend class LoanChannel;

        Loan(LoanChannel* ch, Lease l, bool done) noexcept
            : ch_(ch),
              lease_(std::move(l)),
              done_(done) {}

        void drop_() noexcept {
            if (lease_ == nullptr)
                return;
            seat_assert<OwnerSeat>(ERR_SITE(), "a Loan died off the owner seat");
            bump_(ch_->loans_, -1);
            reset_(*lease_);
            lease_.reset();
        }

        [[nodiscard]] Slot* checked_() const noexcept {
            if (lease_ == nullptr)
                fatal(Error{Errc::slot_range, ERR_SITE(), 0}, "empty Loan");
            return lease_.get();
        }

        LoanChannel* ch_ = nullptr;
        Lease lease_{nullptr, typename Pool::Return{}};
        bool done_ = false;
    };

    class Job {
        TASTY_SEAT_EXEMPT(component);

    public:
        Job() noexcept = default;

        Job(Job&& o) noexcept : ch_(std::exchange(o.ch_, nullptr)), h_(o.h_) {}

        Job& operator=(Job&& o) noexcept {
            if (this != &o) {
                finish_();
                ch_ = std::exchange(o.ch_, nullptr);
                h_ = o.h_;
            }
            return *this;
        }

        Job(const Job&) = delete;
        Job& operator=(const Job&) = delete;

        ~Job() { finish_(); }

        [[nodiscard]] explicit operator bool() const noexcept { return ch_ != nullptr; }

        [[nodiscard]] Slot* get() const noexcept {
            return ch_ == nullptr ? nullptr : &ch_->pool_.at(h_.slot);
        }

        [[nodiscard]] Slot& operator*() const noexcept { return *checked_(); }

        [[nodiscard]] Slot* operator->() const noexcept { return checked_(); }

        [[nodiscard]] PoolSlot slot() const noexcept { return h_.slot; }

        void complete() noexcept { h_.done = true; }

    private:
        friend class LoanChannel;

        Job(LoanChannel* ch, Handoff h) noexcept : ch_(ch), h_(h) {}

        [[nodiscard]] Slot* checked_() const noexcept {
            if (ch_ == nullptr)
                fatal(Error{Errc::slot_range, ERR_SITE(), 0}, "empty Job");
            return &ch_->pool_.at(h_.slot);
        }

        void finish_() noexcept {
            if (ch_ == nullptr)
                return;
            seat_assert<WorkerSeat>(ERR_SITE(), "a Job died off the worker seat");
            bump_(ch_->jobs_, -1);
            if (!ch_->back_.push(h_))
                ch_->breaches_.fetch_add(1, std::memory_order_relaxed);
            ch_->kick_owner_();
            ch_ = nullptr;
        }

        LoanChannel* ch_ = nullptr;
        Handoff h_{};
    };

    static_assert(!std::is_trivially_copyable_v<Loan>);
    static_assert(!std::is_trivially_copyable_v<Job>);

    class Owner {
        TASTY_SEAT_EXEMPT(component);

    public:
        Owner() noexcept = default;

        Owner(Owner&& o) noexcept : ch_(std::exchange(o.ch_, nullptr)) {}

        Owner& operator=(Owner&& o) noexcept {
            if (this != &o)
                ch_ = std::exchange(o.ch_, nullptr);
            return *this;
        }

        Owner(const Owner&) = delete;
        Owner& operator=(const Owner&) = delete;

        [[nodiscard]] explicit operator bool() const noexcept { return ch_ != nullptr; }

        [[nodiscard]] Loan acquire() noexcept { return ch_->acquire(); }

        void send(Loan&& l) noexcept { ch_->send(std::move(l)); }

        [[nodiscard]] Loan reap() noexcept { return ch_->reap(); }

        [[nodiscard]] bool returns_pending() const noexcept { return ch_->returns_pending(); }

        [[nodiscard]] bool has_free() const noexcept { return ch_->has_free(); }

        [[nodiscard]] std::size_t reclaim_all_parked() noexcept {
            return ch_->reclaim_all_parked();
        }

        [[nodiscard]] Ex<void> set_live(std::uint8_t n) noexcept { return ch_->set_live(n); }

        [[nodiscard]] Census census() const noexcept { return ch_->census(); }

        [[nodiscard]] std::uint8_t live() const noexcept { return ch_->live(); }

        [[nodiscard]] std::optional<PoolSlot> index_of(const Loan& l) const noexcept {
            return ch_->index_of(l);
        }

        [[nodiscard]] bool arm_owner() noexcept
            requires SeatMayBlock<OwnerSeat>
        {
            return ch_->arm_owner();
        }

        void disarm_owner() noexcept
            requires SeatMayBlock<OwnerSeat>
        {
            ch_->disarm_owner();
        }

    private:
        friend class LoanChannel;

        explicit Owner(LoanChannel* ch) noexcept : ch_(ch) {}

        LoanChannel* ch_ = nullptr;
    };

    class Worker {
        TASTY_SEAT_EXEMPT(component);

    public:
        Worker() noexcept = default;

        Worker(Worker&& o) noexcept : ch_(std::exchange(o.ch_, nullptr)) {}

        Worker& operator=(Worker&& o) noexcept {
            if (this != &o)
                ch_ = std::exchange(o.ch_, nullptr);
            return *this;
        }

        Worker(const Worker&) = delete;
        Worker& operator=(const Worker&) = delete;

        [[nodiscard]] explicit operator bool() const noexcept { return ch_ != nullptr; }

        [[nodiscard]] Job take() noexcept { return ch_->take(); }

        [[nodiscard]] std::size_t outbound() const noexcept { return ch_->outbound(); }

        [[nodiscard]] bool arm_worker() noexcept
            requires SeatMayBlock<WorkerSeat>
        {
            return ch_->arm_worker();
        }

        void disarm_worker() noexcept
            requires SeatMayBlock<WorkerSeat>
        {
            ch_->disarm_worker();
        }

    private:
        friend class LoanChannel;

        explicit Worker(LoanChannel* ch) noexcept : ch_(ch) {}

        LoanChannel* ch_ = nullptr;
    };

    explicit LoanChannel(WakeRef<WorkerSeat> worker_wake) noexcept
        requires(!SeatMayBlock<OwnerSeat> && SeatMayBlock<WorkerSeat>)
        : worker_wake_(worker_wake.flag()) {}

    explicit LoanChannel(WakeRef<OwnerSeat> owner_wake) noexcept
        requires(SeatMayBlock<OwnerSeat> && !SeatMayBlock<WorkerSeat>)
        : owner_wake_(owner_wake.flag()) {}

    explicit LoanChannel(Polled) noexcept
        requires(SeatMayBlock<OwnerSeat> != SeatMayBlock<WorkerSeat>)
    {}

    LoanChannel(Polled, Polled) noexcept
        requires(SeatMayBlock<OwnerSeat> && SeatMayBlock<WorkerSeat>)
    {}

    LoanChannel(WakeRef<WorkerSeat> worker_wake, WakeRef<OwnerSeat> owner_wake) noexcept
        requires(SeatMayBlock<OwnerSeat> && SeatMayBlock<WorkerSeat>)
        : worker_wake_(worker_wake.flag()),
          owner_wake_(owner_wake.flag()) {}

    LoanChannel(WakeRef<WorkerSeat> worker_wake, Polled) noexcept
        requires(SeatMayBlock<OwnerSeat> && SeatMayBlock<WorkerSeat>)
        : worker_wake_(worker_wake.flag()) {}

    LoanChannel(Polled, WakeRef<OwnerSeat> owner_wake) noexcept
        requires(SeatMayBlock<OwnerSeat> && SeatMayBlock<WorkerSeat>)
        : owner_wake_(owner_wake.flag()) {}

    LoanChannel(const LoanChannel&) = delete;
    LoanChannel& operator=(const LoanChannel&) = delete;
    LoanChannel(LoanChannel&&) = delete;
    LoanChannel& operator=(LoanChannel&&) = delete;

    ~LoanChannel() {
        for (auto& r : reserved_)
            (void)r.release();
    }

    [[nodiscard]] Owner owner() noexcept {
        return minted_.mint(infra::MintGuard::End::first) ? Owner{this} : Owner{};
    }

    [[nodiscard]] Worker worker() noexcept {
        return minted_.mint(infra::MintGuard::End::second) ? Worker{this} : Worker{};
    }

    [[nodiscard]] std::uint32_t breaches() const noexcept {
        const SlotPoolCounters& counters = pool_;
        return breaches_.load(std::memory_order_relaxed) + counters.refusals();
    }

    [[nodiscard]] Loan acquire() noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanChannel::acquire off the owner seat");
        auto l = pool_.acquire();
        if (l == nullptr)
            return Loan{};
        bump_(loans_, 1);
        return Loan{this, std::move(l), false};
    }

    void send(Loan&& l) noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanChannel::send off the owner seat");
        Slot* const s = l.lease_.release();
        if (s == nullptr)
            return;
        bump_(loans_, -1);
        const std::optional<PoolSlot> slot = pool_.index_of(s);
        if (!slot || !out_.push(Handoff{.slot = *slot, .done = false})) {
            breaches_.fetch_add(1, std::memory_order_relaxed);
            reset_(*s);
            (void)Lease{s, typename Pool::Return{&pool_}};
            return;
        }
        kick_worker_();
    }

    [[nodiscard]] Loan reap() noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanChannel::reap off the owner seat");
        const auto h = back_.pop();
        if (!h)
            return Loan{};
        bump_(loans_, 1);
        return Loan{this, Lease{&pool_.at(h->slot), typename Pool::Return{&pool_}}, h->done};
    }

    [[nodiscard]] std::optional<PoolSlot> index_of(const Loan& l) const noexcept {
        return pool_.index_of(l.get());
    }

    [[nodiscard]] Job take() noexcept {
        seat_assert<WorkerSeat>(ERR_SITE(), "LoanChannel::take off the worker seat");
        const auto h = out_.pop();
        if (!h)
            return Job{};
        bump_(jobs_, 1);
        return Job{this, *h};
    }

    [[nodiscard]] bool arm_worker() noexcept
        requires SeatMayBlock<WorkerSeat>
    {
        if (!worker_wake_)
            return false;
        worker_wake_->arm();
        return out_.size() == 0;
    }

    void disarm_worker() noexcept
        requires SeatMayBlock<WorkerSeat>
    {
        if (worker_wake_)
            worker_wake_->disarm();
    }

    [[nodiscard]] bool arm_owner() noexcept
        requires SeatMayBlock<OwnerSeat>
    {
        if (!owner_wake_)
            return false;
        owner_wake_->arm();
        return back_.size() == 0;
    }

    void disarm_owner() noexcept
        requires SeatMayBlock<OwnerSeat>
    {
        if (owner_wake_)
            owner_wake_->disarm();
    }

    [[nodiscard]] std::size_t reclaim_all_parked() noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanChannel::reclaim_all_parked off the owner seat");
        for (auto& r : reserved_)
            r.reset();
        for (std::size_t i = 0; i < N; ++i) {
            const auto h = back_.pop();
            if (!h)
                break;
            reset_(pool_.at(h->slot));
            (void)Lease{&pool_.at(h->slot), typename Pool::Return{&pool_}};
        }
        for (std::size_t i = 0; i < N; ++i) {
            const auto h = out_.pop();
            if (!h)
                break;
            reset_(pool_.at(h->slot));
            (void)Lease{&pool_.at(h->slot), typename Pool::Return{&pool_}};
        }
        jobs_.store(0, std::memory_order_relaxed);
        live_ = N;
        return pool_.available();
    }

    [[nodiscard]] Ex<void> set_live(std::uint8_t n) noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanChannel::set_live off the owner seat");
        if (n == 0 || n > N)
            return std::unexpected(Error{Errc::slot_range, ERR_SITE(), n});

        if (pool_.available() != live_)
            return std::unexpected(Error{Errc::busy, ERR_SITE(), 0});
        for (auto& r : reserved_)
            r.reset();
        for (std::size_t i = 0; i < N; ++i)
            reserved_[i] = pool_.acquire();
        for (std::size_t i = 0; i < N; ++i) {
            const std::optional<PoolSlot> slot = pool_.index_of(reserved_[i].get());
            if (slot && slot->within(PoolSize{n}))
                reserved_[i].reset();
        }
        live_ = n;
        return {};
    }

    [[nodiscard]] Census census() const noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanChannel::census off the owner seat");
        return Census{
            .idle = static_cast<std::uint8_t>(pool_.available()),
            .held_by_owner = loans_.load(std::memory_order_relaxed),
            .outbound = static_cast<std::uint8_t>(out_.size()),
            .held_by_worker = jobs_.load(std::memory_order_relaxed),
            .inbound = static_cast<std::uint8_t>(back_.size()),
            .live = live_,
            .breaches = infra::Tally{breaches()}
        };
    }

    [[nodiscard]] std::size_t outbound() const noexcept { return out_.size(); }

    [[nodiscard]] bool returns_pending() const noexcept { return back_.size() != 0; }

    [[nodiscard]] bool has_free() const noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanChannel::has_free off the owner seat");
        return pool_.available() != 0;
    }

    [[nodiscard]] std::uint8_t live() const noexcept {
        seat_assert<OwnerSeat>(ERR_SITE(), "LoanChannel::live off the owner seat");
        return live_;
    }

    static constexpr std::size_t capacity() noexcept { return N; }

private:
    friend class Loan;
    friend class Job;

    static void reset_([[maybe_unused]] Slot& s) noexcept {
        if constexpr (ResetsOnReap<Slot>)
            s = Slot{};
    }

    static void bump_(std::atomic<std::uint8_t>& a, int d) noexcept {
        a.store(
            static_cast<std::uint8_t>(a.load(std::memory_order_relaxed) + d),
            std::memory_order_relaxed
        );
    }

    void kick_worker_() noexcept {
        if constexpr (SeatMayBlock<WorkerSeat>) {
            if (worker_wake_)
                worker_wake_->kick_if_armed();
        }
    }

    void kick_owner_() noexcept {
        if constexpr (SeatMayBlock<OwnerSeat>) {
            if (owner_wake_)
                owner_wake_->kick_if_armed();
        }
    }

    SpscRing<Handoff, N> out_{};
    SpscRing<Handoff, N> back_{};
    infra::OptRef<WakeFlag> worker_wake_{};
    infra::OptRef<WakeFlag> owner_wake_{};
    std::atomic<std::uint8_t> loans_{0};
    std::atomic<std::uint8_t> jobs_{0};
    infra::MintGuard minted_{};
    std::atomic<std::uint32_t> breaches_{0};
    std::uint8_t live_ = N;
    Pool pool_{};
    Lease reserved_[N]{};
};

}
