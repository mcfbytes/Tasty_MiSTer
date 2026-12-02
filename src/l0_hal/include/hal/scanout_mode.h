// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/fb_picture.h"
#include "os/framebuffer.h"
#include "os/types.h"

namespace mister::hal {

struct ScanoutMode {
    os::PhysAddr base{};
    os::Framebuffer::Mode mode{};

    [[nodiscard]] static constexpr ScanoutMode of(const FbPicture& p) noexcept {
        return ScanoutMode{
            .base = p.first_pixel,
            .mode = {.width = p.width, .height = p.height, .line = p.stride}
        };
    }

    friend constexpr bool operator==(const ScanoutMode& a, const ScanoutMode& b) noexcept {
        return a.base == b.base
            && a.mode.width == b.mode.width
            && a.mode.height == b.mode.height
            && a.mode.line == b.mode.line;
    }
};

}
