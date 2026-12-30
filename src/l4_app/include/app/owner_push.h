// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/board_ops.h"
#include "app/owner_io.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::app {

template <class Op>
[[nodiscard]] inline bool push_dropping(OwnerIo& io, const Op& op) noexcept {
    if (io.inbox.push(op))
        return true;
    io.tally.op_drops.add();
    return false;
}

template <class Op>
[[nodiscard]] inline bool push_refusing(OwnerIo& io, const Op& op) noexcept {
    if (io.inbox.push(op))
        return true;
    io.tally.order_refusals.add();
    return false;
}

inline constexpr unsigned kPushRetries = 50;

[[nodiscard]] bool push_gating(
    OwnerIo& io,
    infra::OptRef<ISleeper> sleeper,
    const proto::LinkOp& op
);

}
