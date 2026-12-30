// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_wire_cells.h"

namespace mister::app {

VideoWireCells::Stats VideoWireCells::stats() const noexcept {
    Stats s{};
    s.staged = infra::Tally{staged.get()};
    s.emitted = infra::Tally{emitted.get()};
    s.stale = infra::Tally{stale.get()};
    s.partial = infra::Tally{partial.get()};
    s.staged_rejected = infra::Tally{staged_rejected.get()};
    s.emit_rejected = infra::Tally{emit_rejected.get()};
    s.rejected = s.staged_rejected.sum(s.emit_rejected);
    s.arm_fail = infra::Tally{arm_fail.get()};
    s.stale_core = infra::Tally{stale_core.get()};
    s.reply_drops = infra::Tally{reply_drops.get()};
    s.settle_bound_fires = infra::Tally{settle_bound_fires.get()};
    return s;
}

VideoWireCells::GeoStats VideoWireCells::geo_stats() const noexcept {
    GeoStats s;
    s.rounds = infra::Tally{geo_rounds.get()};
    s.samples = infra::Tally{geo_samples.get()};
    s.changes = infra::Tally{geo_changes.get()};
    s.resends = infra::Tally{geo_resends.get()};
    s.errors = infra::Tally{geo_errors.get()};
    s.late = infra::Tally{geo_late.get()};
    s.generation = geometry.generation();
    s.reads = infra::Tally{geo_reads.get()};
    s.torn = infra::Tally{geometry.refusals()};
    return s;
}

}
