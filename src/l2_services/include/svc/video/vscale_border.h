// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::svc::video {

struct VscaleBorder {
    std::uint16_t v = 0;

    [[nodiscard]] constexpr bool none() const noexcept { return v == 0; }

    [[nodiscard]] constexpr std::uint32_t trimmed(std::uint32_t window) const noexcept {
        constexpr std::uint32_t kSides = 2;
        constexpr std::uint32_t kMinRemainder = 100;
        std::uint32_t border = kSides * v;
        if ((border + kMinRemainder) > window)
            border = window - kMinRemainder;
        return window - border;
    }

    friend constexpr bool operator==(VscaleBorder, VscaleBorder) noexcept = default;
};

}
