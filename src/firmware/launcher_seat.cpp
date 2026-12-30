// SPDX-License-Identifier: GPL-3.0-or-later
#include "launcher_seat.h"

#include <utility>

#include "infra/prelude.h"
#include "open_verdict.h"
#include "wires.h"

namespace mister::fw {

void LauncherSeat::open(OpenVerdict& verdict) noexcept {
    if (auto host = os::EpollSet::create(); !host) {
        verdict.refuse("T-LAUNCHER: EpollSet::create", host.error());
    } else if (auto fds = stops_.open(launcher_wake_); !fds) {
        verdict.refuse("T-LAUNCHER: ParkFds::create", fds.error());
    } else {
        host_epoll_.emplace(std::move(*host));
        launcher_fds_.emplace(std::move(*fds));
    }
}

void LauncherSeat::latch() noexcept {
    app::launcher::ScanoutChannel::Owner asker = wires_.scanout_.owner();
    if (!asker)
        fatal(Error{Errc::busy, ERR_SITE(), 0}, "scanout owner minted twice");
    launcher_host_.emplace(
        std::move(seated(host_epoll_, "T-LAUNCHER bound past a refused open")),
        app::launcher::LauncherHost::Wiring{
            .demand = wires_.launcher_demand_,
            .state = wires_.launcher_state_,
            .fb_ack = wires_.launcher_fb_ack_,
            .scanout = std::move(asker),
            .console = vt_console_,
            .clock = clock_
        }
    );
}

std::optional<app::launcher::LauncherMain> LauncherSeat::make_main(const MainCx& cx) noexcept {
    if (!launcher_host_ || !launcher_fds_)
        return std::nullopt;
    return std::optional<app::launcher::LauncherMain>{
        std::in_place,
        *launcher_host_,
        std::move(seated(launcher_fds_, "T-LAUNCHER bound past a refused open")),
        cx.wires.pauses.launcher()
    };
}

}
