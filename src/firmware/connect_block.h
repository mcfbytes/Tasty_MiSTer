// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/connect/connect_channel.h"
#include "app/connect/connect_main.h"
#include "app/input/bt_idle_cell.h"
#include "connect_paths.h"
#include "infra/error.h"
#include "infra/xthread/park_fds.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/wake_flag.h"
#include "main_cx.h"
#include "open_verdict.h"
#include "os/clock.h"
#include "os/epoll_set.h"
#include "ui/connect_port.h"

namespace mister::fw {

struct ConnectBlockWires {
    TASTY_SEAT_EXEMPT(boot);

    explicit ConnectBlockWires(xthread::WakeFlag& connect_wake) noexcept : channel_(connect_wake) {}

    app::connect::ConnectChannel channel_;
};

class ConnectBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    ConnectBlock(
        const ConnectPaths& paths,
        ConnectBlockWires& wires,
        xthread::WakeFlag& connect_wake,
        const app::input::BtIdleCell& bt_idle,
        OpenVerdict& verdict
    ) noexcept;
    ConnectBlock(const ConnectBlock&) = delete;
    ConnectBlock& operator=(const ConnectBlock&) = delete;

    [[nodiscard]] ui::ConnectPort& port() noexcept { return port_; }

    void latch(const os::IClock& clock) noexcept;
    [[nodiscard]] std::optional<app::connect::ConnectMain> make_main(const MainCx& cx) noexcept;

    ConnectBlockWires& wires_;
    const app::input::BtIdleCell& bt_idle_;
    std::optional<os::EpollSet> epoll_;
    std::optional<xthread::ParkFds> fds_;
    ui::ConnectPort port_;
    std::optional<app::connect::ConnectHost> host_;

private:
    ConnectPaths paths_;
};

}
