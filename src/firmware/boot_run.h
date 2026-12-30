// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/link_standing.h"
#include "infra/seat.h"
#include "process_standup.h"

namespace mister::app {
class LinkSession;
class RtMain;
class SessionOwner;
}

namespace mister::hal {
class IBoardLink;
class IBridgeSequencer;
}

namespace mister::fw {

class Hub;
class SessionMode;

class BootRun {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Wiring {
        const SessionMode& mode;
        app::LinkSession& session;
        app::SessionOwner& owner;
        app::RtMain& rt;
        Hub& hub;
        app::BootHandoff& handoff;
        ProcessStandup::ExitPath& exit;
        hal::IBoardLink& link;
        hal::IBridgeSequencer& bridges;
        bool awaits_usb;
    };

    explicit BootRun(const Wiring& wiring) noexcept;

    [[nodiscard]] ProcessStandup::Exit run(hal::LinkStanding standing);

private:
    Wiring wiring_;
};

}
