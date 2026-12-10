// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/uart_view.h"

namespace mister::app {

UartView uart_view_of(std::string_view effective_core, const UartBinding& binding) noexcept {
    UartView v{};
    (void)v.core.assign(effective_core);
    v.binding = binding;
    return v;
}

}
