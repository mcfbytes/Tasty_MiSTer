// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "os/types.h"
#include "svc/video/adv7513_reg_write.h"

namespace mister::svc::video::adv7513 {

inline constexpr std::uint8_t kHotplugBits = 0xC0;
inline constexpr std::uint8_t kEdidReadyBit = 0x04;

struct IntBits {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr IntBits hotplug() noexcept { return IntBits{kHotplugBits}; }

    [[nodiscard]] constexpr IntBits pending_hotplug() const noexcept {
        return IntBits{static_cast<std::uint8_t>(v & kHotplugBits)};
    }

    [[nodiscard]] constexpr bool edid_ready() const noexcept { return (v & kEdidReadyBit) != 0; }

    [[nodiscard]] constexpr bool none() const noexcept { return v == 0; }

    [[nodiscard]] constexpr RegWrite write_row(os::I2cReg reg) const noexcept {
        return RegWrite{reg, v};
    }

    friend constexpr bool operator==(IntBits, IntBits) = default;
};

}
