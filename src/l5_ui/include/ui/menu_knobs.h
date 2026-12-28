// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "ui/info_window_knobs.h"
#include "ui/menu_lock_knobs.h"
#include "ui/viewport_policy.h"

namespace mister::svc {
class ConfigSnapshot;
}

namespace mister::ui {

struct MenuKnobs {
    TASTY_SEAT_RESIDENT(Ui);

    ViewportPolicy viewport{};
    bool hide_datecode = false;
    bool remember_last_core = false;
    MenuLockKnobs lock{};
    InfoWindowKnobs info{};
    friend constexpr bool operator==(const MenuKnobs&, const MenuKnobs&) = default;
};

[[nodiscard]] MenuKnobs menu_knobs_of(const svc::ConfigSnapshot& cfg) noexcept;

}
