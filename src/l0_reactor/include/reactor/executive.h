// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <utility>

#include <sys/epoll.h>

#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/rt_latency.h"
#include "infra/tally.h"
#include "infra/xthread/rt_stats.h"
#include "infra/xthread/telemetry.h"
#include "infra/unique_fd.h"
#include "infra/xthread/wake_flag.h"
#include "reactor/core_state.h"
#include "reactor/deadline_miss_sink.h"
#include "reactor/round_timer.h"
#include "reactor/round_timing.h"
#include "reactor/service_slot.h"
#include "reactor/tick_deadline.h"
#include "reactor/tick_no.h"
#include "reactor/types.h"
#include "reactor/link_decoder_decl.h"
#include "reactor/wire_token.h"
#include "infra/seat.h"

namespace mister::reactor {

class Executive {
    TASTY_SEAT_RESIDENT(RT);

public:
    struct Wiring {
        infra::OptRef<RoundTimer> round_timer{};

        infra::OptRef<IDeadlineMissSink> miss_log{};
    };

    [[nodiscard]] static Ex<Executive> create(
        xthread::RtStats& stats,
        xthread::WakeFlag& wake,
        const Wiring& wiring
    );

    [[nodiscard]] Ex<void> bind(const ServiceTable& services, CoreState& state);

    void enter() noexcept;

    void block() noexcept;

    bool dispatch_ready() noexcept;

    [[nodiscard]] bool take_stop() noexcept;

    enum class OffTick : std::uint8_t { Rest, Serve };

    void service_round(IWireToken& wire, OffTick off_tick = OffTick::Rest) noexcept;

    [[nodiscard]] bool round_unclaimed() const noexcept { return !round_claimed_; }

    void end_round(RoundTail tail) noexcept;

    void settle() noexcept;

    [[nodiscard]] Ex<void> fault() const noexcept { return fault_; }

    [[nodiscard]] const infra::RtLatency& latency() const noexcept { return latency_; }

    std::size_t service_count() const noexcept { return services_.size(); }

    void service_on_caller(IWireToken& wire) noexcept;

    [[nodiscard]] bool run_entered() const noexcept { return entered_.generation().held(); }

    [[nodiscard]] infra::Tally caller_pass_refusals() const noexcept {
        return caller_pass_refusals_;
    }

    static constexpr std::uint8_t kClaimStreakMax = 4;

    infra::Tally claim_yields() const noexcept { return claim_yields_; }

    Executive(Executive&&) noexcept;
    Executive(const Executive&) = delete;
    Executive& operator=(const Executive&) = delete;
    Executive& operator=(Executive&&) = delete;

private:
    friend struct ExecutiveTestAccess;

    Executive(xthread::RtStats& stats, xthread::WakeFlag& wake, const Wiring& wiring)
        : stats_(stats),
          wake_(wake),
          miss_log_(wiring.miss_log),
          round_timer_(wiring.round_timer) {}

    void sweep_rows_(bool swept, OffTick off_tick, IWireToken& wire);
    void run_service(ServiceSlot row, RoundSegment seg, IWireToken& wire);

    xthread::RtStats& stats_;
    infra::RtLatency latency_{};
    UniqueFd epfd_;
    xthread::WakeFlag& wake_;

    struct RowState {
        TASTY_SEAT_RESIDENT(RT);
        TickNo next_due{};
        std::uint8_t claim_streak = 0;
    };

    ServiceTable services_{};
    infra::IndexedArray<RowState, kMaxServices, ServiceSlot> rows_{};
    infra::Tally claim_yields_{};
    infra::OptRef<CoreState> core_state_;
    TickNo tick_count_{};
    TickDeadline tick_ = TickDeadline::held();
    bool tick_held_ = false;
    infra::OptRef<IDeadlineMissSink> miss_log_;
    infra::OptRef<RoundTimer> round_timer_;
    bool bound_in_round_ = false;

    bool round_claimed_ = false;
    bool swept_ = false;
    MonoInstant t_wake_{};
    static constexpr int kMaxEvents = 16;
    epoll_event evs_[kMaxEvents] = {};
    int n_ready_ = 0;
    Ex<void> fault_{};

    xthread::Telemetry<bool, SeatTag::RT> entered_{};
    infra::Tally caller_pass_refusals_{};

    xthread::WakeFlag::Cursor stop_seen_;
};

}
