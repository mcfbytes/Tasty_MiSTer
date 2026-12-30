// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/launcher/launcher_demand.h"
#include "app/launcher/launcher_fb_ack.h"
#include "app/input/launcher_key_bridge.h"
#include "app/launcher_state.h"
#include "app/launcher/scanout_channel.h"
#include "app/launcher/scanout_relay.h"
#include "device_block.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_wake.h"
#include "os/uinput_keyboard.h"

namespace mister::fw {

struct LauncherBlockWires {
    TASTY_SEAT_EXEMPT(boot);

    explicit LauncherBlockWires(xthread::WakeRef<SeatTag::Launcher> launcher_wake) noexcept
        : scanout_(launcher_wake) {}

    app::LauncherStateCell launcher_state_{};
    app::launcher::LauncherDemandCell launcher_demand_{};
    app::launcher::LauncherFbAckCell launcher_fb_ack_{};
    app::launcher::ScanoutChannel scanout_;
};

class LauncherBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    LauncherBlock(LauncherBlockWires& wires, xthread::WakeRef<SeatTag::Launcher> launcher_wake)
        : wires_(wires),
          launcher_wake_(launcher_wake),
          scanout_relay_{mint_worker_()} {}

    LauncherBlock(const LauncherBlock&) = delete;
    LauncherBlock& operator=(const LauncherBlock&) = delete;

    [[nodiscard]] DeviceBlock::Parts::Frontend device_front() noexcept;

    [[nodiscard]] DeviceBlock::Parts::Frontend console_front() noexcept;

    LauncherBlockWires& wires_;
    os::UinputKeyboard uinput_{};
    app::input::LauncherKeyBridge launcher_keys_{uinput_};
    xthread::WakeRef<SeatTag::Launcher> launcher_wake_;
    app::launcher::ScanoutRelay scanout_relay_;

private:
    [[nodiscard]] app::launcher::ScanoutChannel::Worker mint_worker_() noexcept;
};

}
