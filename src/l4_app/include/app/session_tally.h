// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::app {

struct SessionTally {
    TASTY_SEAT_RESIDENT(RT);
    infra::Tally mailbox_write_drops{};
    infra::Tally link_ops_encoded{};
    infra::Tally link_op_drops{};
    infra::Tally link_op_misrouted{};

    infra::Tally stale_owner_steps{};

    infra::Tally start_refused_drops{};

    infra::Tally core_made_drops{};

    infra::Tally identity_record_refusals{};

    infra::Tally resets_pulsed{};

    infra::Tally load_facts_refusals{};

    infra::Tally osd_close_hooks{};

    infra::Tally pad_ops_off_carrier{};

    infra::Tally off_link_op_refusals{};
    infra::Tally off_link_op_overflows{};

    infra::Tally leaving_expiries{};

    Error last_error{};
};

}
