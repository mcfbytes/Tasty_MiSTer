// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/capture/frame_arena.h"
#include "app/picture_pixels.h"
#include "app/rgb_rows.h"
#include "infra/seat.h"

namespace mister::app::capture {

class HalfScaler {
    TASTY_SEAT_RESIDENT(Encode);

public:
    HalfScaler() noexcept = default;
    HalfScaler(const HalfScaler&) = delete;
    HalfScaler& operator=(const HalfScaler&) = delete;

    [[nodiscard]] RgbRows picture(PicturePixels width, const RgbRows& rgb) noexcept;

    void release() noexcept { arena_.release(); }

private:
    FrameArena arena_{};
};

}
