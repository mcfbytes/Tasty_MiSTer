// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/uart_view.h"

namespace mister::app {

UartView uart_view_of(
    std::string_view effective_core,
    const UartBinding& binding,
    UartBinding::Tokens tokens,
    CoreScope scope
) noexcept {
    UartView v{};
    (void)v.core.assign(effective_core);
    v.scope = scope;
    v.binding = binding;
    v.uart = BaudMenu::of(binding.uart(), tokens.uart);
    v.midi = BaudMenu::of(binding.midi(), tokens.midi);
    return v;
}

}
