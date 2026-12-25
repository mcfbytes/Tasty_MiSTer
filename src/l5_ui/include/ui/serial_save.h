// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/uart_binding.h"
#include "app/uart_persist.h"

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::ui {

[[nodiscard]] bool arm_serial_save(
    app::recents::UiWriteLane& lane,
    std::string_view core,
    app::UartPersist pair,
    const app::UartBinding::SpeedsFile& speeds
) noexcept;

}
