// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/pcm/companion_host.h"
#include "app/pcm/mailbox_relay.h"
#include "app/pcm/pcm_main.h"
#include "app/pcm/pcm_ring_feeder.h"
#include "boot_parts.h"
#include "cores/servant_factories.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/wake_flag.h"
#include "open_verdict.h"
#include "os/clock.h"
#include "os/monotonic_clock.h"
#include "svc/vfs.h"
#include "thread_assembly.h"

namespace mister::fw {

class PcmBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Parts {
        app::pcm::PcmRingFeeder& feeder;
        app::pcm::MailboxRelay& mailbox;
        app::pcm::CompanionHost& host;
        infra::OptRef<app::pcm::PcmMain> main{};
    };

    PcmBlock(
        const BootParts& plat,
        os::MonotonicClock& clock,
        xthread::WakeFlag& main_wake,
        OpenVerdict& verdict
    ) noexcept;
    PcmBlock(const PcmBlock&) = delete;
    PcmBlock& operator=(const PcmBlock&) = delete;

    [[nodiscard]] Parts parts() noexcept;

    [[nodiscard]] app::pcm::PcmRingFeeder::Commands& commands() noexcept { return pcm_commands_; }

    void install_servants() noexcept;

    void open_seat(ThreadAssembly::SeatMains& mains) noexcept;

private:
    [[nodiscard]] std::optional<app::pcm::PcmMain> open_main_(
        xthread::WakeFlag& main_wake,
        OpenVerdict& verdict
    ) noexcept;

    xthread::WakeFlag pcm_wake_;
    app::pcm::PcmRingFeeder::Commands pcm_commands_{pcm_wake_};
    app::pcm::PcmRingFeeder pcm_feeder_;
    app::pcm::MailboxRelay mailbox_relay_{pcm_wake_};
    app::pcm::CompanionHost companion_host_{pcm_wake_};
    std::optional<app::pcm::PcmMain> pcm_main_;

    const svc::Vfs& vfs_;
    os::MonotonicClock& clock_;
};

}
