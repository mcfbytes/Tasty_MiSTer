// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/dial_emitter.h"

#include "svc/input/dial_report.h"
#include "svc/types.h"

namespace mister::app::input {

void DialEmitter::publish(
    bool muted,
    svc::InputGates gates,
    svc::input::InputService& svc,
    PadEgress& pads
) noexcept {

    const infra::Tally binds = pads.binds();
    const infra::Tally gate_ends = pads.gate_ends();
    const bool reset = reset_seen_.take(edge_reset_);
    if (reset || binds != binds_seen_ || gate_ends != gate_ends_seen_)
        gate_.forget_carried();
    binds_seen_ = binds;
    gate_ends_seen_ = gate_ends;
    for (const svc::PlayerIndex p : svc::kPlayers) {
        const svc::input::DialGate::Facts out = gate_.admit(p, svc.take_dials(p), gates, muted);
        if (out.paddle && pads.paddle(p, *out.paddle)) {
            gate_.carried(p, out);
            activity_.add();
        }
        if (!out.spin)
            continue;
        if (pads.spinner(p, *out.spin))
            activity_.add();
        else
            gate_.refused(p, *out.spin);
    }
}

}
