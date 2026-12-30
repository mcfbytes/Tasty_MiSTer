// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/dip_choices.h"
#include "app/dip_labels.h"
#include "app/identity_latch.h"
#include "app/tx_digest_cell.h"
#include "infra/prelude.h"
#include "infra/seat_role.h"

namespace mister::app {

struct LinkSessionCells {
    TASTY_SEAT_EXEMPT(boot);
    LinkSessionCells() = default;
    LinkSessionCells(const LinkSessionCells&) = delete;
    LinkSessionCells& operator=(const LinkSessionCells&) = delete;

    IdentityLatch identity;
    DipLabelsCell dip_labels{};
    DipChoicesCell dip_choices{};
    TxDigestCell tx_digest{};
};

}
