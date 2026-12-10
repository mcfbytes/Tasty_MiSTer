// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "svc/types.h"
#include "svc/video/cec_knobs.h"
#include "svc/video/cec_message.h"
#include "svc/video/cec_opcode.h"
#include "svc/video/cec_route.h"
#include "svc/video/cec_state_machine.h"
#include "svc/video/cec_types.h"

namespace mister::svc::video {

[[nodiscard]] CecPhysicalAddress cec_physical_address(std::span<const std::byte> edid) noexcept;

[[nodiscard]] CecLogicalAddress cec_logical_address(CecPhysicalAddress pa) noexcept;

[[nodiscard]] constexpr CecOpcode cec_opcode_of(const CecMessage& m) noexcept {
    return m.opcode;
}

struct CecKeyChoice {
    std::optional<EvdevCode> with_menu{};
    std::optional<EvdevCode> without_menu{};

    [[nodiscard]] constexpr std::optional<EvdevCode> pick(bool menu_present) const noexcept {
        return menu_present ? with_menu : without_menu;
    }
};

enum class CecUserControl : std::uint8_t {
    Select = 0x00,
    Up = 0x01,
    Down = 0x02,
    Left = 0x03,
    Right = 0x04,
    RootMenu = 0x09,
    Exit = 0x0D,
    Number0 = 0x20,
    Number1 = 0x21,
    Number2 = 0x22,
    Number3 = 0x23,
    Number4 = 0x24,
    Number5 = 0x25,
    Number6 = 0x26,
    Number7 = 0x27,
    Number8 = 0x28,
    Number9 = 0x29,
    ChannelUp = 0x30,
    ChannelDown = 0x31,
    Play = 0x44,
    Stop = 0x45,
    Pause = 0x46,
    Rewind = 0x48,
    FastForward = 0x49,
    F1Blue = 0x71,
    F2Red = 0x72,
    F3Green = 0x73,
    F4Yellow = 0x74,
};

[[nodiscard]] constexpr CecUserControl cec_user_control_of(std::uint8_t byte) noexcept {
    return static_cast<CecUserControl>(byte);
}

[[nodiscard]] std::optional<CecKeyChoice> cec_key_of(CecUserControl code) noexcept;

namespace cec_frames {

inline constexpr std::string_view kOsdName = "MiSTer";

[[nodiscard]] CecMessage active_source(CecRoute r, CecPhysicalAddress pa) noexcept;
[[nodiscard]] CecMessage request_active_source(CecRoute r) noexcept;
[[nodiscard]] CecMessage image_view_on(CecRoute r) noexcept;
[[nodiscard]] CecMessage standby(CecRoute r) noexcept;
[[nodiscard]] CecMessage report_physical_address(CecRoute r, CecPhysicalAddress pa) noexcept;

[[nodiscard]] CecMessage set_osd_name(CecRoute r, std::string_view name) noexcept;
[[nodiscard]] CecMessage device_vendor_id(CecRoute r) noexcept;
[[nodiscard]] CecMessage cec_version(CecRoute r) noexcept;

[[nodiscard]] CecMessage report_power_status(CecRoute r) noexcept;

[[nodiscard]] CecMessage menu_status(CecRoute r) noexcept;
}

}
