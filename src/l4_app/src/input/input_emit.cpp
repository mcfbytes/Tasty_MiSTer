// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/seat.h"
#include "app/input/input_emit.h"

#include <algorithm>

#include "os/timespec.h"

namespace mister::app::input {

void InputEmit::on_rt_round(hal::ISpiTransport& link, Round round, CoreEdgeSeq core_edge_seq) {

    TASTY_SEAT_BODY(InputEmit);
    n_rt_rounds_.add(1);

    if (core_edge_seq != wm_core_edge_seq_) {
        wm_core_edge_seq_ = core_edge_seq;
        ps2_.forget();
    }

    if (round.live) {
        if (round.tick && !round.front_end)
            ps2_.probe(link);
        ps2_.service(link);
    }
    cells_.counts.publish(counts());
}

void InputEmit::apply_edge_reset() {
    TASTY_SEAT_BODY(InputEmit);
    if (reset_seen_.take(edge_reset_)) {
        em_.joysticks().reset_edges();
        n_edge_reset_.add(1);
        cells_.counts.publish(counts());
    }
}

void InputEmit::relay(bool gated) noexcept {
    TASTY_SEAT_BODY(InputEmit);
    em_.gate_pads(gated);
    answer_relay_();
    const std::optional<proto::link::PadRelay> moved = em_.take_relay();
    if (!moved || !relay_ends_.input_rx)
        return;

    const os::MonoInstant at{
        std::chrono::duration_cast<os::MonoInstant::duration>(clock_.now().time_since_epoch())
    };
    cells_.relay.publish(*moved);
    relay_tally_.publishes.add();
    if (relay_owed_)
        relay_tally_.superseded.add();
    if (!relay_ends_.route) {

        relay_tally_.unbound.add();
        relay_tally_.input_gated = moved->gated;
        relay_owed_.reset();
    } else if (const auto route = relay_ends_.route->sample()) {
        if (route.value.bound) {

            const bool held_gated = relay_tally_.input_gated
                && (!relay_owed_ || relay_owed_->gated);
            relay_tally_.input_gated = held_gated && moved->gated;
            relay_owed_ = RelayOwed{.seq = moved->seq, .gated = moved->gated, .at = at};
        } else {

            relay_tally_.unbound.add();
            relay_tally_.input_gated = moved->gated;
            relay_owed_.reset();
        }
    }

    relay_ends_.input_rx->request_wake();
}

void InputEmit::answer_relay_() noexcept {
    if (!relay_owed_ || !relay_ends_.route)
        return;
    const auto r = relay_ends_.route->sample();
    if (!r)
        return;
    if (r.value.relay_seq == relay_owed_->seq) {
        relay_tally_.acked.add();
        relay_tally_.lag_last = us_between(relay_owed_->at, r.value.relay_read.at);
        relay_tally_.lag_max = std::max(relay_tally_.lag_max, relay_tally_.lag_last);
    } else if (r.value.bound) {
        return;
    }

    relay_tally_.input_gated = relay_owed_->gated;
    relay_owed_.reset();
}

InputEmit::Counts InputEmit::counts() const noexcept {
    Counts c{};
    c.rt_rounds = infra::Tally{n_rt_rounds_.get()};
    c.rt_errors = infra::Tally{ps2_.errors()};
    c.edge_resets = infra::Tally{n_edge_reset_.get()};
    return c;
}

}
