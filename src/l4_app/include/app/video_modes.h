// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <ratio>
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

    [[nodiscard]] float line_khz() const noexcept { return rate_of(line, kTicksPerMilli); }

    [[nodiscard]] float frame_hz() const noexcept { return rate_of(frame, kTicksPerSecond); }

    [[nodiscard]] float output_hz() const noexcept {
        return rate_of(output_frame, kTicksPerSecond);
    }

    friend bool operator==(const VideoModes&, const VideoModes&) = default;

private:
    static constexpr float kTicksPerSecond = static_cast<float>(
        svc::video::FabricTicks::period::den
    );
    static constexpr float kTicksPerMilli = kTicksPerSecond / static_cast<float>(std::milli::den);

    static float rate_of(svc::video::FabricTicks period, float ticks) noexcept {
        return period == svc::video::FabricTicks::zero()
            ? 0.f
            : ticks / static_cast<float>(period.count());
    }
};

static_assert(std::is_trivially_copyable_v<VideoModes>);

}
