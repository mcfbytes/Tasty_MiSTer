// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::app::hd {

enum class LogoRotation : std::uint8_t { Upright, Left, Right };

struct FrontEndLogoKnobs {
    bool show = false;
    LogoRotation rotation = LogoRotation::Upright;
    bool direct_video = false;

    friend constexpr bool operator==(const FrontEndLogoKnobs&, const FrontEndLogoKnobs&) noexcept =
        default;
};

}
