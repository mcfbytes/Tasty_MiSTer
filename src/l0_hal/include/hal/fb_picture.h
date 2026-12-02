// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/fb_layout.h"
#include "hal/fb_scan_box.h"
#include "os/screen_types.h"
#include "os/types.h"

namespace mister::hal {

struct FbPicture {
    os::PhysAddr first_pixel{};
    os::ScreenColumns width{};
    os::ScreenLines height{};
    os::LineBytes stride{};
    FbLayout layout{};
    FbScanBox window{};

    [[nodiscard]] constexpr bool one_to_one() const noexcept {
        return window == FbScanBox::whole(width, height);
    }

    [[nodiscard]] constexpr bool line_fits() const noexcept {
        return width.packed_line(layout.pixel_bytes()) <= stride;
    }

    friend constexpr bool operator==(const FbPicture&, const FbPicture&) = default;
};

}
