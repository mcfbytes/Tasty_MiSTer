// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "api_block.h"
#include "app/hd/hd_renderer_fault.h"
#include "boot_parts.h"
#include "connect_block.h"
#include "ground.h"
#include "hd_osd_block.h"
#include "launcher_block.h"
#include "session_mode.h"

namespace mister::fw {

struct MenuWires final : SessionMode::Wires {
    TASTY_SEAT_EXEMPT(boot);

    MenuWires(const BootParts& plat, Ground& ground) noexcept
        : hd{ground.wakes.hd_wake},
          connect{ground.wakes.connect_wake},
          api{ground.wakes} {
        (void)plat;
    }

    MenuWires(const MenuWires&) = delete;
    MenuWires& operator=(const MenuWires&) = delete;

    LauncherBlockWires launcher;
    HdOsdBlockWires hd;

    app::hd::HdFatalCell hd_fatal{};
    ConnectBlockWires connect;
    ApiBlockWires api;
};

}
