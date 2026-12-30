// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "os/screen_types.h"

namespace mister::hal {

struct FbScanBox {

    static constexpr os::ScreenColumn kPastColumn{4095};
    static constexpr os::ScreenLine kPastLine{4095};

    os::ScreenColumn x0{};
    os::ScreenColumn x1{};
    os::ScreenLine y0{};
    os::ScreenLine y1{};

    [[nodiscard]] static constexpr FbScanBox at(
        os::ScreenColumn x,
        os::ScreenLine y,
        os::ScreenColumns w,
        os::ScreenLines h
    ) noexcept {
        return FbScanBox{x, x.last_of(w), y, y.last_of(h)};
    }

    [[nodiscard]] static constexpr FbScanBox whole(
        os::ScreenColumns w,
        os::ScreenLines h
    ) noexcept {
        return at(os::ScreenColumn{}, os::ScreenLine{}, w, h);
    }

    [[nodiscard]] static constexpr FbScanBox past_columns(
        os::ScreenColumns w,
        os::ScreenLines h
    ) noexcept {
        return at(kPastColumn, os::ScreenLine{}, w, h);
    }

    friend constexpr bool operator==(const FbScanBox&, const FbScanBox&) = default;
};

}
