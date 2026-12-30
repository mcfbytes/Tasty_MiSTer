// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

#include "infra/xthread/kick_policy.h"
#include "infra/mint_guard.h"
#include "infra/opt_ref.h"
#include "infra/xthread/release_gen.h"
#include "infra/seat.h"
#include "infra/xthread/wake_flag.h"

namespace mister::infra::xthread {

template <
    class Kind,
    KickPolicy Kick = EventFdKick,
    SeatTag AskerSeat = SeatTag::Unbound,
    SeatTag WorkerSeat = SeatTag::Unbound>
class BasicReleaseLatch {
    TASTY_SEAT_MEDIATOR(Any, Any);
    static_assert(
        AskerSeat == SeatTag::Unbound || WorkerSeat == SeatTag::Unbound || AskerSeat != WorkerSeat,
        "a release latch asks one worker seat from another"
    );
    static_assert(std::is_enum_v<Kind>, "Kind is an enum ordered weakest..strongest");
    static_assert(sizeof(Kind) == 1, "the kind packs into the ask word's low byte");
    static_assert(
        std::is_unsigned_v<std::underlying_type_t<Kind>>,
        "a signed kind would sign-extend into the generation bits"
    );
    static_assert(std::atomic<ReleaseGen>::is_always_lock_free);

public:
    struct Ticket {
        ReleaseGen gen;
    };

    struct Taken {
        ReleaseGen gen;
        Kind kind;
    };

    class Asker {
        TASTY_SEAT_EXEMPT(component);

    public:
        Asker(Asker&& o) noexcept
            : latch_(std::exchange(o.latch_, {})),
              last_asked_(o.last_asked_),
              handed_(o.handed_),
              last_kind_(o.last_kind_) {}

        Asker& operator=(Asker&& o) noexcept {
            if (this != &o) {
                latch_ = std::exchange(o.latch_, {});
                last_asked_ = o.last_asked_;
                handed_ = o.handed_;
                last_kind_ = o.last_kind_;
            }
            return *this;
        }

        Asker(const Asker&) = delete;
        Asker& operator=(const Asker&) = delete;

        [[nodiscard]] explicit operator bool() const noexcept { return latch_.has_value(); }

        Ticket ask(Kind k) noexcept {
            seat_assert<AskerSeat>(ERR_SITE(), "ReleaseLatch::ask off its asker seat");
            if (outstanding() && handed_ != last_asked_ && !(k > last_kind_))
                return newest();
            last_asked_ = last_asked_.next();
            last_kind_ = k;
            latch_->ask_.store(Ask::of(last_asked_, k), std::memory_order_release);
            latch_->worker_wake_.kick_if_armed();
            return newest();
        }

        void handed_over() noexcept {
            seat_assert<AskerSeat>(ERR_SITE(), "ReleaseLatch::handed_over off its asker seat");
            handed_ = last_asked_;
        }

        [[nodiscard]] Ticket newest() const noexcept { return Ticket{last_asked_}; }

        [[nodiscard]] bool released(Ticket t) const noexcept {
            seat_assert<AskerSeat>(ERR_SITE(), "ReleaseLatch::released off its asker seat");
            return latch_->done_.load(std::memory_order_acquire).covers(t.gen);
        }

        [[nodiscard]] bool released() const noexcept { return released(newest()); }

        [[nodiscard]] bool outstanding() const noexcept {
            seat_assert<AskerSeat>(ERR_SITE(), "ReleaseLatch::outstanding off its asker seat");
            return !last_asked_.is_none() && !released();
        }

    private:
        friend class BasicReleaseLatch;
        Asker() noexcept = default;

        explicit Asker(BasicReleaseLatch& latch) noexcept : latch_(latch) {}

        infra::OptRef<BasicReleaseLatch> latch_{};
        ReleaseGen last_asked_{};
        ReleaseGen handed_{};
        Kind last_kind_{};
    };

    class Worker {
        TASTY_SEAT_EXEMPT(component);

    public:
        Worker(Worker&& o) noexcept : latch_(std::exchange(o.latch_, {})), taken_(o.taken_) {}

        Worker& operator=(Worker&& o) noexcept {
            if (this != &o) {
                latch_ = std::exchange(o.latch_, {});
                taken_ = o.taken_;
            }
            return *this;
        }

        Worker(const Worker&) = delete;
        Worker& operator=(const Worker&) = delete;

        [[nodiscard]] explicit operator bool() const noexcept { return latch_.has_value(); }

        [[nodiscard]] std::optional<Taken> take() noexcept {
            seat_assert<WorkerSeat>(ERR_SITE(), "ReleaseLatch::take off its worker seat");
            const Ask w = latch_->ask_.load(std::memory_order_acquire);
            if (w.gen() == taken_)
                return std::nullopt;
            taken_ = w.gen();
            return Taken{w.gen(), w.kind()};
        }

        void done(Taken t) noexcept {
            seat_assert<WorkerSeat>(ERR_SITE(), "ReleaseLatch::done off its worker seat");
            answer_(t.gen);
        }

        void answer_through(ReleaseGen g) noexcept {
            seat_assert<WorkerSeat>(ERR_SITE(), "ReleaseLatch::answer_through off its worker seat");
            if (g.covers(taken_))
                taken_ = g;
            answer_(g);
        }

        [[nodiscard]] bool pending() const noexcept {
            seat_assert<WorkerSeat>(ERR_SITE(), "ReleaseLatch::pending off its worker seat");
            return latch_->ask_.load(std::memory_order_acquire).gen() != taken_;
        }

    private:
        friend class BasicReleaseLatch;
        Worker() noexcept = default;

        explicit Worker(BasicReleaseLatch& latch) noexcept : latch_(latch) {}

        void answer_(ReleaseGen g) noexcept {
            if (latch_->done_.load(std::memory_order_relaxed).covers(g))
                return;
            latch_->done_.store(g, std::memory_order_release);
            if (latch_->asker_wake_)
                latch_->asker_wake_->kick_if_armed();
        }

        infra::OptRef<BasicReleaseLatch> latch_{};
        ReleaseGen taken_{};
    };

    explicit BasicReleaseLatch(
        BasicWakeFlag<Kick>& worker_wake,
        infra::OptRef<BasicWakeFlag<Kick>> asker_wake = {}
    ) noexcept
        : worker_wake_(worker_wake),
          asker_wake_(asker_wake) {}

    BasicReleaseLatch(const BasicReleaseLatch&) = delete;
    BasicReleaseLatch& operator=(const BasicReleaseLatch&) = delete;

    [[nodiscard]] Asker asker() noexcept {
        if (!minted_.mint(infra::MintGuard::End::first))
            return Asker{};
        return Asker{*this};
    }

    [[nodiscard]] Worker worker() noexcept {
        if (!minted_.mint(infra::MintGuard::End::second))
            return Worker{};
        return Worker{*this};
    }

    [[nodiscard]] ReleaseGen asked() const noexcept {
        return ask_.load(std::memory_order_acquire).gen();
    }

private:
    struct Ask {
        std::uint32_t v = 0;

        [[nodiscard]] static constexpr Ask of(ReleaseGen g, Kind k) noexcept {
            return Ask{(g.v << (sizeof(Kind) * CHAR_BIT)) | static_cast<std::uint32_t>(k)};
        }

        [[nodiscard]] constexpr ReleaseGen gen() const noexcept {
            return ReleaseGen{v >> (sizeof(Kind) * CHAR_BIT)};
        }

        [[nodiscard]] constexpr Kind kind() const noexcept { return static_cast<Kind>(v); }

        friend constexpr bool operator==(Ask, Ask) = default;
    };

    static_assert(std::atomic<Ask>::is_always_lock_free);

    enum : std::size_t { kCacheLineBytes = 64 };

    std::atomic<Ask> ask_{};
    alignas(kCacheLineBytes) std::atomic<ReleaseGen> done_{};
    BasicWakeFlag<Kick>& worker_wake_;
    infra::OptRef<BasicWakeFlag<Kick>> asker_wake_;
    infra::MintGuard minted_{};
};

}
