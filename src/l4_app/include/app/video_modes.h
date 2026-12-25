// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <type_traits>

#include "hal/pixel_clock_mhz.h"
#include "infra/seat.h"
#include "svc/resolution.h"
#include "svc/video/fabric_ticks.h"

namespace mister::app {

struct VideoModes {
    TASTY_SEAT_EXEMPT(component);

    svc::Resolution core{};
    bool interlaced = false;

    svc::video::FabricTicks line{};
    svc::video::FabricTicks frame{};
    svc::Resolution output{};
    std::optional<hal::PixelClockMhz> clock{};
    svc::video::FabricTicks output_frame{};
    friend bool operator==(const VideoModes&, const VideoModes&) = default;
};

static_assert(std::is_trivially_copyable_v<VideoModes>);

}
