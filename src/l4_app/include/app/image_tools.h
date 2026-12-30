// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/enum_set.h"
#include "infra/seat.h"

namespace mister::app {

enum class ImageTool : std::uint8_t {
    CardCheckHelper,
    ExfatFsck,
    Uartmode,
    MlinkUtil,
    Agetty,
    kCount,
};

struct ImageTools {
    TASTY_SEAT_EXEMPT(component);
    infra::EnumSet<ImageTool> missing{};

    [[nodiscard]] constexpr bool has(ImageTool tool) const noexcept {
        return !missing.contains(tool);
    }
};

inline constexpr const char* kCardCheckHelperPath = "/usr/sbin/mister-fsck-exfat";
inline constexpr const char* kExfatFsckPath = "/usr/sbin/fsck.exfat";

struct ImageToolPaths {
    TASTY_SEAT_EXEMPT(component);
    const char* card_check_helper = kCardCheckHelperPath;
    const char* exfat_fsck = kExfatFsckPath;
    const char* uartmode = "/usr/sbin/uartmode";
    const char* mlinkutil = "/sbin/mlinkutil";
    const char* agetty = "/sbin/agetty";

    [[nodiscard]] constexpr const char* of(ImageTool tool) const noexcept {
        switch (tool) {
            case ImageTool::CardCheckHelper:
                return card_check_helper;
            case ImageTool::ExfatFsck:
                return exfat_fsck;
            case ImageTool::Uartmode:
                return uartmode;
            case ImageTool::MlinkUtil:
                return mlinkutil;
            case ImageTool::Agetty:
                return agetty;
            case ImageTool::kCount:
                break;
        }
        return "";
    }
};

[[nodiscard]] ImageTools probe_image_tools(const ImageToolPaths& paths = {}) noexcept;

}
