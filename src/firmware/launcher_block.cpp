// SPDX-License-Identifier: GPL-3.0-or-later
#include "launcher_block.h"

#include "infra/opt_ref.h"
#include "infra/prelude.h"

namespace mister::fw {

DeviceBlock::Parts::Frontend LauncherBlock::device_front() noexcept {
    DeviceBlock::Parts::Frontend front = console_front();
    front.launcher_demand = infra::OptRef{wires_.launcher_demand_};
    front.launcher_wake = launcher_wake_;
    return front;
}

DeviceBlock::Parts::Frontend LauncherBlock::console_front() noexcept {
    return DeviceBlock::Parts::Frontend{
        .launcher_state = infra::OptRef<const app::LauncherStateCell>{wires_.launcher_state_},
        .launcher_keys = infra::OptRef<app::input::LauncherKeyBridge>{launcher_keys_},
        .grants_uart = true,
    };
}

app::launcher::ScanoutChannel::Worker LauncherBlock::mint_worker_() noexcept {
    app::launcher::ScanoutChannel::Worker w = wires_.scanout_.worker();
    if (!w)
        fatal(Error{Errc::busy, ERR_SITE(), 0}, "scanout worker minted twice");
    return w;
}

}
