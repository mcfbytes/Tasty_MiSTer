// SPDX-License-Identifier: GPL-3.0-or-later
#include "fabric_gate.h"

namespace mister::fw {

GateRead read_gate(const hal::IBoardLink& link) {
    const hal::LinkStanding standing = link.standing();
    if (standing == hal::LinkStanding::StandsBy)
        return {.standing = standing, .ready = std::nullopt};
    return {.standing = standing, .ready = link.ready()};
}

GateVerdict gate_verdict(
    GateRead read,
    const hal::BoardProfile& board,
    const SessionMode::Traits& traits
) noexcept {
    if (read.standing == hal::LinkStanding::StandsBy)
        return GateVerdict::ContinueDark;
    if (read.ready.value_or(false))
        return GateVerdict::Continue;
    if (board.verified && traits.not_ready_quits_clean)
        return GateVerdict::QuitClean;
    return GateVerdict::Fail;
}

}
