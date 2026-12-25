// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/menu_claim.h"

#include <utility>

namespace mister::app::input {

void MenuClaim::on_switch() noexcept {
    (void)svc_.withhold_claimed();
    switching_ = true;
}

void MenuClaim::on_core(bool front_end) noexcept {
    front_end_ = front_end;
    switching_ = false;
}

bool MenuClaim::serve(bool menu_up) noexcept {
    const bool owns = menu_up || front_end_;

    if (switching_ && owns)
        return false;
    switching_ = false;
    const bool had = std::exchange(owns_, owns);
    if (owns && !had)
        svc_.claim_held();
    return had && !owns && svc_.withhold_claimed();
}

}
