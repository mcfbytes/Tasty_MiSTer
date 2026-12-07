// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/pcm/mailbox_relay.h"
#include "app/pcm/pcm_ring_feeder.h"
#include "boot_parts.h"
#include "ground.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/vfs.h"

namespace mister::fw {

struct PcmWires {
    TASTY_SEAT_EXEMPT(boot);

    PcmWires(const BootParts& plat, Ground& ground) noexcept;
    PcmWires(const PcmWires&) = delete;
    PcmWires& operator=(const PcmWires&) = delete;

    app::pcm::PcmRingFeeder::Commands commands_;
    app::pcm::PcmRingFeeder feeder_;
    app::pcm::MailboxRelay mailbox_;
};

}
