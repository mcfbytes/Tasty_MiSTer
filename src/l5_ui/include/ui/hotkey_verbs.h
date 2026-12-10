// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/ui_event.h"

namespace mister::ui {

struct PageContext;

class HotkeyVerbs {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] bool take(const UiEvent& ev, PageContext& ctx);

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    infra::Tally refusals_{};
};

}
