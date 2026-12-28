// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "hal/types.h"
#include "os/ff_strength.h"

namespace mister::proto::user_io {

struct WheelForces {
    bool active = false;
    bool centres = false;
    os::FfStrength constant{};
    os::FfStrength spring{};
    os::FfStrength damper{};
    os::FfStrength friction{};
    os::FfStrength vibration{};

    [[nodiscard]] static constexpr std::optional<WheelForces> of(
        std::span<const hal::LinkWord, 4> words
    ) noexcept {
        constexpr std::uint8_t kMark = 0xFB;
        constexpr hal::LinkWord kActive{0x01};
        constexpr hal::LinkWord kCentres{0x02};
        const hal::LinkWord head = words[0];
        if (head.high_byte() != kMark)
            return std::nullopt;
        return WheelForces{
            .active = head.intersects(kActive),
            .centres = head.intersects(kCentres),
            .constant = os::FfStrength::of_signed(std::bit_cast<std::int16_t>(words[1])),
            .spring = os::FfStrength::of_byte(words[2].high_byte()),
            .damper = os::FfStrength::of_byte(words[2].low_byte()),
            .friction = os::FfStrength::of_byte(words[3].high_byte()),
            .vibration = os::FfStrength::of_byte(words[3].low_byte())
        };
    }

    friend constexpr bool operator==(const WheelForces&, const WheelForces&) = default;
};

}
