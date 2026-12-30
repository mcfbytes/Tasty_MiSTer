// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "app/image_tools.h"
#include "infra/path_text.h"
#include "infra/seat.h"

namespace mister::app {

enum class CardCheckStep : std::uint8_t { Status, Check, Schedule, Cancel };

enum class CardChecker : std::uint8_t { Helper, Plain, None };

[[nodiscard]] constexpr CardChecker checker_of(const ImageTools& tools) noexcept {
    if (tools.has(ImageTool::CardCheckHelper))
        return CardChecker::Helper;
    return tools.has(ImageTool::ExfatFsck) ? CardChecker::Plain : CardChecker::None;
}

[[nodiscard]] constexpr bool needs_the_menu(CardCheckStep step) noexcept {
    return step == CardCheckStep::Check || step == CardCheckStep::Schedule;
}

struct CardCheckPaths {
    TASTY_SEAT_EXEMPT(component);
    const char* helper = kCardCheckHelperPath;
    const char* fsck = kExfatFsckPath;
    const char* mounts = "/proc/mounts";
    const char* mount_point = "/media/fat";

    const char* fallback_device = "/dev/mmcblk0p1";
};

[[nodiscard]] std::optional<infra::PathText> card_device(
    std::string_view mounts_text,
    std::string_view mount_point
) noexcept;

}
