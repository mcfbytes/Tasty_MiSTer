// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "app/hd/front_end_logo_knobs.h"
#include "app/hd/hd_frame_rate.h"
#include "app/hd/hd_reading.h"

namespace mister::app::hd {

struct HdRenderKnobs {
    HdFrameRate rate = kHdDefaultFrameRate;
    FrontEndLogoKnobs logo{};
    HdReading reading{};

    friend constexpr bool operator==(const HdRenderKnobs&, const HdRenderKnobs&) noexcept = default;
};

static_assert(std::is_trivially_copyable_v<HdRenderKnobs>);

}
