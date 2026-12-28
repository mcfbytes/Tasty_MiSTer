// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/ui_vt_console.h"

#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "vt_ops.h"

namespace mister::os {

std::optional<VtNumber> UiVtConsole::active() noexcept {
    TASTY_SEAT_BODY(UiVtConsole);
    return vt_ops::active();
}

std::optional<bool> UiVtConsole::text_mode(VtNumber vt) noexcept {
    TASTY_SEAT_BODY(UiVtConsole);
    return vt_ops::text_mode(vt);
}

void UiVtConsole::graphics(VtNumber vt) noexcept {
    TASTY_SEAT_BODY(UiVtConsole);
    vt_ops::graphics(vt);
}

void UiVtConsole::text(VtNumber vt) noexcept {
    TASTY_SEAT_BODY(UiVtConsole);
    vt_ops::text(vt);
}

void UiVtConsole::cursor(VtNumber vt, bool shown) noexcept {
    TASTY_SEAT_BODY(UiVtConsole);
    vt_ops::cursor(vt, shown);
}

}
