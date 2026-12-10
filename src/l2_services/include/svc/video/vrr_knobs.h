// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "svc/video/vrr_types.h"

namespace mister::svc::video {

enum class VrrMode : std::uint8_t { Off, Detect, FreeSync, VesaForum, Fabric };

[[nodiscard]] constexpr VrrMode vrr_mode_of(std::uint8_t ini) noexcept {
    return ini <= static_cast<std::uint8_t>(VrrMode::Fabric) ? static_cast<VrrMode>(ini)
                                                             : VrrMode::Off;
}

struct VrrKnobs {
    VrrMode mode = VrrMode::Off;
    std::optional<VrrHz> vesa_rate{};
    std::optional<VrrHz> refresh_min{};
    std::optional<VrrHz> refresh_max{};
    friend constexpr bool operator==(const VrrKnobs&, const VrrKnobs&) = default;
};

}
