// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/ui_vt_switch.h"

#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "vt_ops.h"

namespace mister::os {

std::optional<VtNumber> UiVtSwitch::active() noexcept {
    TASTY_SEAT_BODY(UiVtSwitch);
    return vt_ops::active();
}

Ex<void> UiVtSwitch::activate(VtNumber vt) noexcept {
    TASTY_SEAT_BODY(UiVtSwitch);
    return vt_ops::activate(vt);
}

void UiVtSwitch::blank(VtNumber vt) noexcept {
    TASTY_SEAT_BODY(UiVtSwitch);
    vt_ops::blank(vt);
}

void UiVtSwitch::restore_text(VtNumber vt) noexcept {
    TASTY_SEAT_BODY(UiVtSwitch);
    vt_ops::restore_text(vt);
}

}
