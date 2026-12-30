// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/launcher/launcher_host.h"
#include "app/launcher/launcher_main.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/park_wake.h"
#include "launcher_block.h"
#include "main_cx.h"
#include "open_verdict.h"
#include "os/clock.h"
#include "os/epoll_set.h"
#include "os/linux_vt_console.h"
#include "seat_stops.h"

namespace mister::fw {

class LauncherSeat {
    TASTY_SEAT_EXEMPT(boot);

public:
    LauncherSeat(
        LauncherBlockWires& wires,
        xthread::WakeRef<SeatTag::Launcher> launcher_wake,
        SeatStops& stops,
        const os::IClock& clock
    ) noexcept
        : wires_(wires),
          launcher_wake_(launcher_wake),
          stops_(stops),
          clock_(clock) {}

    LauncherSeat(const LauncherSeat&) = delete;
    LauncherSeat& operator=(const LauncherSeat&) = delete;

    void open(OpenVerdict& verdict) noexcept;

    void latch() noexcept;
    [[nodiscard]] std::optional<app::launcher::LauncherMain> make_main(const MainCx& cx) noexcept;

private:
    LauncherBlockWires& wires_;
    xthread::WakeRef<SeatTag::Launcher> launcher_wake_;
    SeatStops& stops_;
    const os::IClock& clock_;
    os::LinuxVtConsole vt_console_{};
    std::optional<os::EpollSet> host_epoll_;
    std::optional<xthread::SeatParkFds<SeatTag::Launcher>> launcher_fds_;
    std::optional<app::launcher::LauncherHost> launcher_host_;
};

}
