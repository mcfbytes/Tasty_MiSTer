// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/api/api_main.h"
#include "app/connect/connect_main.h"
#include "app/hd/hd_osd_main.h"
#include "app/launcher/launcher_main.h"
#include "infra/seat.h"

namespace mister::fw {

struct LatchedMains {
    TASTY_SEAT_EXEMPT(boot);

    std::optional<app::launcher::LauncherMain> launcher;
    std::optional<app::hd::HdOsdMain> hd;
    std::optional<app::connect::ConnectMain> connect;
    std::optional<app::api::ApiMain> api;
};

}
