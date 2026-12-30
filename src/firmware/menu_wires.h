// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>

#include "api_block.h"
#include "app/hd/hd_renderer_fault.h"
#include "app/ui_page_record.h"
#include "boot_parts.h"
#include "connect_block.h"
#include "ground.h"
#include "hd_osd_block.h"
#include "launcher_block.h"
#include "mode_front.h"
#include "mode_wires.h"
#include "os/process_title.h"

namespace mister::fw {

struct MenuWires final : ModeWires {
    TASTY_SEAT_EXEMPT(boot);

    MenuWires(const BootParts& plat, Ground& ground) noexcept
        : launcher{ground.wakes.launcher_wake},
          hd{ground.wakes.hd_wake},
          connect{ground.wakes.connect_wake},
          api{ground.wakes} {
        (void)plat;
    }

    MenuWires(const MenuWires&) = delete;
    MenuWires& operator=(const MenuWires&) = delete;

    [[nodiscard]] std::unique_ptr<ModeFront> front(
        const BootParts& plat,
        Ground& ground,
        std::optional<os::ProcessTitle> title
    ) override;
    [[nodiscard]] FatalPath fatal_path() const noexcept override;

    LauncherBlockWires launcher;
    HdOsdBlockWires hd;

    app::hd::HdFatalCell hd_fatal{};

    app::UiPageCell ui_pages{};
    ConnectBlockWires connect;
    ApiBlockWires api;
};

}
