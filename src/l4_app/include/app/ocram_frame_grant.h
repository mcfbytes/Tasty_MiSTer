// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/ocram.h"
#include "hal/ocram_lane_arg.h"

namespace mister::app {

struct OcramFrameGrant {
    hal::ocram::RingLend lend{};
    std::optional<hal::ocram::LaneShape> shape{};

    bool captures = false;

    bool ide_frames = false;

    [[nodiscard]] bool granted() const noexcept { return lend.lent() && shape.has_value(); }

    [[nodiscard]] static constexpr bool playable_on(const hal::ocram::LaneShape& shape) noexcept {
        using Sel = hal::ocram::LaneArg::Sel;
        return shape.serves(Sel::Uio) && shape.serves(Sel::OsdVga);
    }
};

}
