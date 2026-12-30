// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/pcm/companion_wires.h"
#include "app/pcm/mailbox_relay.h"
#include "app/pcm/pcm_feed_wires.h"
#include "ground.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::fw {

struct PcmWires {
    TASTY_SEAT_EXEMPT(boot);

    explicit PcmWires(Ground& ground) noexcept;
    PcmWires(const PcmWires&) = delete;
    PcmWires& operator=(const PcmWires&) = delete;

    app::pcm::PcmCommands commands_;
    app::pcm::PcmFeedWires feed_;
    app::pcm::MailboxRelay mailbox_;
    app::pcm::CompanionWires companion_;
};

}
