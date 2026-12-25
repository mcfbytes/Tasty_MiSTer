// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"
#include "ui/ui_event.h"

namespace mister::ui {

struct PageContext;

class HotkeyVerbs {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] bool take(const UiEvent& ev, PageContext& ctx);

    [[nodiscard]] static bool claims(svc::EvdevCode code) noexcept;

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    infra::Tally refusals_{};
};

}
