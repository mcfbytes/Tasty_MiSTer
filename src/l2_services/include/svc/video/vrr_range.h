// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "svc/video/vrr_types.h"

namespace mister::svc::video {

struct VrrRange {
    VrrHz min{};
    VrrHz max{};
    friend constexpr bool operator==(VrrRange, VrrRange) = default;
};

}
