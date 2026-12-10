// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <utility>

namespace mister::svc::video {

enum class CecOpcode : std::uint8_t {
    ImageViewOn = 0x04,
    Standby = 0x36,
    UserControlPressed = 0x44,
    UserControlReleased = 0x45,
    GiveOsdName = 0x46,
    SetOsdName = 0x47,
    RoutingChange = 0x80,
    ActiveSource = 0x82,
    GivePhysicalAddress = 0x83,
    ReportPhysicalAddress = 0x84,
    RequestActiveSource = 0x85,
    SetStreamPath = 0x86,
    DeviceVendorId = 0x87,
    GiveDeviceVendorId = 0x8C,
    MenuRequest = 0x8D,
    MenuStatus = 0x8E,
    GiveDevicePowerStatus = 0x8F,
    ReportPowerStatus = 0x90,
    CecVersion = 0x9E,
    GetCecVersion = 0x9F,
};

[[nodiscard]] constexpr CecOpcode cec_opcode_of_byte(std::uint8_t byte) noexcept {
    return static_cast<CecOpcode>(byte);
}

[[nodiscard]] constexpr std::uint8_t wire_of(CecOpcode op) noexcept {
    return std::to_underlying(op);
}

}
