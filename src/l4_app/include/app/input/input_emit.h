// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "app/pad_relay_tally.h"
#include "app/link_rx_channel.h"
#include "app/pad_relay_cell.h"
#include "app/pad_route.h"
#include "app/types.h"
#include "hal/spi_transport.h"
#include "hal/thread_map.h"
#include "hal/types.h"
#include "proto/link/core_session.h"
#include "proto/link_router.h"
#include "infra/prelude.h"
#include "proto/link/spi_ps2_decoder.h"
#include "svc/input/input_emitter.h"
#include "infra/tally.h"
#include "infra/xthread/counter.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/link/pad_relay.h"
#include "infra/xthread/telemetry.h"
#include "infra/xthread/wake_flag.h"
#include "os/clock.h"

namespace mister::app::input {

struct InputEmitCounts {
    infra::Tally rt_rounds{};
    infra::Tally rt_errors{};
    infra::Tally edge_resets{};
};

struct alignas(64) InputEmitCells {
    TASTY_SEAT_EXEMPT(boot);
    InputEmitCells() = default;
    InputEmitCells(const InputEmitCells&) = delete;
    InputEmitCells& operator=(const InputEmitCells&) = delete;

    xthread::Telemetry<InputEmitCounts, SeatTag::RT> counts{};
    PadRelayCell relay{};
};

struct PadRelayEnds {
    infra::OptRef<LinkRxChannel<SeatTag::Input>> input_rx{};
    infra::OptRef<const PadRouteCell> route{};
};

class InputEmit {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr SeatTag kSeat = SeatTag::RT;

    using Counts = InputEmitCounts;

    using CountsCell = xthread::Telemetry<Counts, SeatTag::RT>;

    InputEmit(
        const xthread::WakeFlag& edge_reset,
        proto::ILinkRouter& router,
        const os::IClock& clock,
        InputEmitCells& cells,
        PadRelayEnds relay = {}
    ) noexcept
        : edge_reset_(edge_reset),
          clock_(clock),
          cells_(cells),
          ps2_(router),
          relay_ends_(relay) {}

    InputEmit(const InputEmit&) = delete;
    InputEmit& operator=(const InputEmit&) = delete;

    struct Round {
        bool tick = false;
        bool live = false;
        bool front_end = false;
    };

    void on_rt_round(hal::ISpiTransport& link, Round round, CoreEdgeSeq core_edge_seq);

    void apply_edge_reset();

    void relay(bool gated) noexcept;

    svc::input::InputEmitter& emitter() noexcept { return em_; }

    const svc::input::InputEmitter& emitter() const noexcept { return em_; }

    Counts counts() const noexcept;

    [[nodiscard]] const PadRelayTally& relay_tally() const noexcept { return relay_tally_; }

private:
    void answer_relay_() noexcept;

    svc::input::InputEmitter em_{};

    const xthread::WakeFlag& edge_reset_;

    const os::IClock& clock_;

    InputEmitCells& cells_;

    proto::link::SpiPs2Decoder ps2_;

    xthread::WakeFlag::Cursor reset_seen_{};

    CoreEdgeSeq wm_core_edge_seq_{};

    PadRelayEnds relay_ends_;

    struct RelayOwed {
        infra::Tally seq{};
        bool gated = false;
        os::MonoInstant at{};
    };

    std::optional<RelayOwed> relay_owed_{};
    PadRelayTally relay_tally_{};

    xthread::Counter n_rt_rounds_{};
    xthread::Counter n_edge_reset_{};
};

static_assert(
    hal::highest_fifo_seat(hal::kSeatPolicyTable) == InputEmit::kSeat,
    "item: this lane has no thread of its own. Its body is step "
    "(3) of app::RtMain::round, whose serve() runs on T-RT — "
    "the ONE row holding the strictly highest FIFO priority "
    "(INVARIANT 1), so this join rejects every other seat. Seating "
    "it elsewhere would mean the emitter runs on a thread that is "
    "not the executive's, and every SPI write input makes would be "
    "a SECOND writer of the GPO shadow word hal::GpoGpiPort exists "
    "to solely own (a CORRECTNESS requirement, not tuning)."
);
static_assert(
    hal::seat_of(hal::kSeatPolicyTable, InputEmit::kSeat).policy == hal::SchedPolicy::Fifo
        && hal::seat_of(hal::kSeatPolicyTable, InputEmit::kSeat).prio
            > hal::seat_of(hal::kSeatPolicyTable, SeatTag::Input).prio,
    "item: this lane DRAINS what the decode lane publishes, on "
    "the round the executive owns. At or below the decode lane's "
    "priority the decode lane could refill what this lane drains "
    "faster than it is drained."
);
static_assert(
    !hal::may_share_rt_cpu(SeatTag::Input),
    "item: the producer and the consumer of the input crossings sit on "
    "DIFFERENT cores — that is what makes every cell's wait-free "
    "single-writer discipline worth its cost, and what keeps "
    "device-rate decode work off the RT core (see rt_cpu_reserved)."
);

}
