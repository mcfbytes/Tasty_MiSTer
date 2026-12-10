// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/menu_key_hold.h"

#include <linux/input-event-codes.h>

namespace mister::ui {

namespace {

constexpr proto::KeyCode kMenuKey{KEY_F12};

}

bool MenuKeyHold::on_code(proto::KeyCode code, Time now) noexcept {
    TASTY_SEAT_BODY(MenuKeyHold);
    if (code.code() != kMenuKey)
        return false;
    if (code.is_release()) {
        const bool spent = fired_;
        down_at_.reset();
        fired_ = false;
        return spent;
    }

    if (!down_at_) {
        down_at_ = now;
        fired_ = false;
    }
    return false;
}

bool MenuKeyHold::fire(Time now, std::chrono::milliseconds hold) noexcept {
    TASTY_SEAT_BODY(MenuKeyHold);
    if (!down_at_ || fired_ || now - *down_at_ < hold)
        return false;
    fired_ = true;
    return true;
}

std::optional<MenuKeyHold::Time> MenuKeyHold::due(std::chrono::milliseconds hold) const noexcept {
    TASTY_SEAT_BODY(MenuKeyHold);
    if (!down_at_ || fired_)
        return std::nullopt;
    return *down_at_ + hold;
}

void MenuKeyHold::reset() noexcept {
    TASTY_SEAT_BODY(MenuKeyHold);
    down_at_.reset();
}

}
