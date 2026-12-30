// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/pcm/companion_host.h"
#include "app/pcm/mailbox_relay.h"
#include "app/pcm/pcm_feed_wires.h"
#include "app/pcm/pcm_main.h"
#include "app/pcm/pcm_ring_feeder.h"
#include "boot_parts.h"
#include "cores/servant_factories.h"
#include "ground.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/pause_latch.h"
#include "infra/xthread/wake_flag.h"
#include "main_cx.h"
#include "open_verdict.h"
#include "pcm_wires.h"
#include "os/clock.h"
#include "os/monotonic_clock.h"
#include "svc/vfs.h"

namespace mister::fw {

class PcmBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Parts {
        app::pcm::PcmRingFeeder& feeder;
        app::pcm::MailboxRelay& mailbox;
        app::pcm::CompanionHost& host;
    };

    PcmBlock(const BootParts& plat, Ground& ground, PcmWires& wires) noexcept;
    PcmBlock(const PcmBlock&) = delete;
    PcmBlock& operator=(const PcmBlock&) = delete;

    [[nodiscard]] Parts parts() noexcept;

    [[nodiscard]] app::pcm::PcmCommands& commands() noexcept { return wires_.commands_; }

    void install_servants() noexcept;

    [[nodiscard]] std::optional<app::pcm::PcmMain> make_main(const MainCx& cx) noexcept;

private:
    [[nodiscard]] std::optional<xthread::SeatParkFds<SeatTag::Pcm>> open_fds_() noexcept;

    PcmWires& wires_;
    Ground& ground_;

    app::pcm::PcmRingFeeder feeder_;
    app::pcm::CompanionHost companion_host_;
    std::optional<xthread::SeatParkFds<SeatTag::Pcm>> pcm_fds_;

    const svc::Vfs& vfs_;
};

}
