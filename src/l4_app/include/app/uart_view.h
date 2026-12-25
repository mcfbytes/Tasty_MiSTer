// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>
#include <type_traits>

#include "app/baud_menu.h"
#include "app/core_scope.h"
#include "app/uart_binding.h"
#include "app/uart_handoff.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

struct UartView {
    TASTY_SEAT_EXEMPT(const_shared);

    FixedStr<kUartNameMax, StrFit::Clip> core{};

    CoreScope scope{};
    UartBinding binding{};

    BaudMenu uart{};
    BaudMenu midi{};

    [[nodiscard]] constexpr bool capable() const noexcept {
        return !core.empty() && binding.capable();
    }

    [[nodiscard]] constexpr const BaudMenu& menu(BaudSpace space) const noexcept {
        switch (space) {
            case BaudSpace::Uart:
                return uart;
            case BaudSpace::Midi:
                return midi;
            case BaudSpace::Mlink:
                return kMlinkMenu;
        }
        return uart;
    }
};

static_assert(std::is_trivially_copyable_v<UartView>);

using UartViewCell = xthread::Telemetry<UartView, SeatTag::Main>;

[[nodiscard]] UartView uart_view_of(
    std::string_view effective_core,
    const UartBinding& binding,
    UartBinding::Tokens tokens = {},
    CoreScope scope = {}
) noexcept;

}
