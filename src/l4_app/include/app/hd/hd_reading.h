// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"

namespace mister::app::hd {

enum class HdTextSize : std::uint8_t { Normal, Large };
enum class HdContrast : std::uint8_t { Standard, High };
enum class HdPanelFill : std::uint8_t { Translucent, Opaque };

[[nodiscard]] constexpr HdTextSize text_size_of_ini(bool set) noexcept {
    return set ? HdTextSize::Large : HdTextSize::Normal;
}

[[nodiscard]] constexpr HdContrast contrast_of_ini(bool set) noexcept {
    return set ? HdContrast::High : HdContrast::Standard;
}

[[nodiscard]] constexpr HdPanelFill panel_fill_of_ini(bool set) noexcept {
    return set ? HdPanelFill::Opaque : HdPanelFill::Translucent;
}

struct HdReading {
    TASTY_SEAT_EXEMPT(const_shared);
    HdTextSize text = HdTextSize::Normal;
    HdContrast contrast = HdContrast::Standard;
    HdPanelFill panel = HdPanelFill::Translucent;

    friend constexpr bool operator==(const HdReading&, const HdReading&) noexcept = default;
};

}
