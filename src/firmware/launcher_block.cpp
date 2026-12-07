// SPDX-License-Identifier: GPL-3.0-or-later
#include "launcher_block.h"

#include <utility>

#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "open_verdict.h"
#include "wires.h"

namespace mister::fw {

DeviceBlock::Parts::Frontend LauncherBlock::device_front() noexcept {
    return DeviceBlock::Parts::Frontend{
        .launcher_demand = infra::OptRef{wires_.launcher_demand_},
        .launcher_wake = infra::OptRef<xthread::WakeFlag>{launcher_wake_},
        .launcher_state = infra::OptRef<const app::LauncherStateCell>{wires_.launcher_state_},
        .launcher_keys = infra::OptRef<app::input::LauncherKeyBridge>{launcher_keys_},
        .grants_uart = true,
    };
}

app::launcher::ScanoutChannel::Worker LauncherBlock::mint_worker_() noexcept {
    app::launcher::ScanoutChannel::Worker w = scanout_channel_.worker();
    if (!w)
        fatal(Error{Errc::busy, ERR_SITE(), 0}, "scanout worker minted twice");
    return w;
}

void LauncherBlock::open_fds(OpenVerdict& verdict) noexcept {
    if (auto host = os::EpollSet::create(); !host) {
        verdict.refuse("T-LAUNCHER: EpollSet::create", host.error());
    } else if (auto fds = xthread::ParkFds::create(launcher_wake_); !fds) {
        verdict.refuse("T-LAUNCHER: ParkFds::create", fds.error());
    } else {
        host_epoll_.emplace(std::move(*host));
        launcher_fds_.emplace(std::move(*fds));
    }
}

void LauncherBlock::latch(DeviceBlock& device) noexcept {
    app::launcher::ScanoutChannel::Owner asker = scanout_channel_.owner();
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
            .clock = device.clock()
        }
    );
}

std::optional<app::launcher::LauncherMain> LauncherBlock::make_main(const MainCx& cx) noexcept {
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
