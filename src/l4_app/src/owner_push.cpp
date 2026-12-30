// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/owner_push.h"

#include <chrono>

#include "app/board_ops.h"
#include "infra/prelude.h"
#include "proto/link_op.h"

namespace mister::app {

bool push_gating(OwnerIo& io, infra::OptRef<ISleeper> sleeper, const proto::LinkOp& op) {
    for (unsigned t = 0; t < kPushRetries; ++t) {
        if (io.inbox.push(op))
            return true;

        sleep_ms(sleeper, std::chrono::milliseconds{1});
    }
    io.tally.op_drops.add();
    return false;
}

}
