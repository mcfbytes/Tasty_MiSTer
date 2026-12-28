// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "boards/agilex5/agilex5_fb_scanout.h"
#include "hal/block_view.h"
#include "os/delay.h"

namespace mister::boards::agilex5 {

struct FbScanoutTestAccess {
    [[nodiscard]] static FbScanout attach(
        hal::BlockView<Layout> block,
        os::IDelay& delay
    ) noexcept {
        FbScanout s(delay);
        s.attached_.emplace(block);
        return s;
    }
};

}
