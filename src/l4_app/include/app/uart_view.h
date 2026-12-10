// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>
#include <type_traits>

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
    UartBinding binding{};
};

static_assert(std::is_trivially_copyable_v<UartView>);

using UartViewCell = xthread::Telemetry<UartView, SeatTag::Main>;

[[nodiscard]] UartView uart_view_of(
    std::string_view effective_core,
    const UartBinding& binding
) noexcept;

}
