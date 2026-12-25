// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

#include "svc/input/advanced_map.h"
#include "svc/types.h"

namespace mister::app::input {

enum class ChordHold : std::uint8_t {
    None,
    Ok,
    Menu,
};

struct CapturedChord {
    svc::input::AdvancedCodes codes{};
    ChordHold hold = ChordHold::None;
    bool closed = false;

    [[nodiscard]] constexpr std::span<const svc::EvdevCode> pressed() const noexcept {
        const auto end = std::ranges::find_if(codes, [](svc::EvdevCode c) { return c.is_unset(); });
        return {codes.begin(), end};
    }

    friend constexpr bool operator==(const CapturedChord&, const CapturedChord&) = default;
};

}
