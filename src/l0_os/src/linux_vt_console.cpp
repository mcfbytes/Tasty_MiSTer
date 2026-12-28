// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/linux_vt_console.h"

#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "vt_ops.h"

namespace mister::os {

std::optional<VtNumber> LinuxVtConsole::active() noexcept {
    TASTY_SEAT_BODY(LinuxVtConsole);
    return vt_ops::active();
}

Ex<void> LinuxVtConsole::activate(VtNumber vt) noexcept {
    TASTY_SEAT_BODY(LinuxVtConsole);
    return vt_ops::activate(vt);
}

void LinuxVtConsole::blank(VtNumber vt) noexcept {
    TASTY_SEAT_BODY(LinuxVtConsole);
    vt_ops::blank(vt);
}

void LinuxVtConsole::restore_text(VtNumber vt) noexcept {
    TASTY_SEAT_BODY(LinuxVtConsole);
    vt_ops::restore_text(vt);
}

}
