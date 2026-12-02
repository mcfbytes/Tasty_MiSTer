// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "hal/fb_layout.h"
#include "infra/byte_count.h"
#include "os/screen_types.h"

namespace mister::hal {

struct ScanoutLimits {
    FbLayout layout{};
    os::ScreenColumns max_width{};
    os::ScreenLines max_height{};
    os::LineBytes stride_grid{};
    infra::ByteCount base_align{};
    infra::ByteCount slot_pitch{};
};

}
