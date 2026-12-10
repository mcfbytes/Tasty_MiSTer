// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "svc/video/vrr_types.h"

namespace mister::svc::video {

struct VrrSituation {
    bool front_end = false;
    bool direct_video = false;
    bool edid_valid = false;
    bool vsync_adjust = false;
    bool core_supports_vrr = false;
    std::optional<VrrHz> measured_rate{};
    FabricTicks core_frame{};
};

}
