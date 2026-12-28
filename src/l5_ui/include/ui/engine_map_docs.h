// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/input/device_roster.h"
#include "ui/advanced_doc.h"
#include "ui/gun_cal_doc.h"
#include "ui/kbd_remap_doc.h"
#include "app/map_sources.h"

namespace mister::app::input {
struct CaptureHit;
}

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::ui {

[[nodiscard]] bool forget_joystick_maps(
    const app::input::RosterEntry& device,
    std::string_view core,
    app::recents::UiWriteLane& writes
);

[[nodiscard]] bool forget_joymap(
    const app::input::CaptureHit& lock,
    std::string_view core,
    app::recents::UiWriteLane& writes
);

}
