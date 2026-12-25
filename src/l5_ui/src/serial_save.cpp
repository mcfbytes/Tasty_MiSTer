// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/serial_save.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "app/recents/ui_write_lane.h"

namespace mister::ui {

bool arm_serial_save(
    app::recents::UiWriteLane& lane,
    std::string_view core,
    app::UartPersist pair,
    const app::UartBinding::SpeedsFile& speeds
) noexcept {
    using Lane = app::recents::UiWriteLane;
    constexpr std::size_t kFiles = 2;
    const auto mode_name = app::UartBinding::Files::mode_name(core);
    const auto speeds_name = app::UartBinding::Files::speeds_name(core);
    if (!mode_name || !speeds_name)
        return false;

    if (lane.in_flight() + kFiles > Lane::kDepth)
        return false;
    const auto mode_bytes = app::UartBinding::Files::mode_to_card(pair);
    const auto speed_bytes = speeds.to_card();
    return lane.arm(mode_name->view(), std::as_bytes(std::span<const std::uint8_t>{mode_bytes}))
               .has_value()
        && lane.arm(speeds_name->view(), std::as_bytes(std::span<const std::uint8_t>{speed_bytes}))
               .has_value();
}

}
