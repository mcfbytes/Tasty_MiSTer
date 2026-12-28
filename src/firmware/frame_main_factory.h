// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "ground.h"
#include "main_cx.h"
#include "reactor/frame_main.h"

namespace mister::fw {

[[nodiscard]] inline std::optional<reactor::FrameMain> make_frame_main(
    reactor::FrameClock* clock,
    const MainCx& cx
) noexcept {
    if (clock == nullptr)
        return std::nullopt;
    return std::optional<reactor::FrameMain>{
        std::in_place,
        *clock,
        cx.ground.stops.of(SeatTag::Frame)
    };
}

}
