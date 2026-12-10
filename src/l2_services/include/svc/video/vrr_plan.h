// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "svc/video/vrr_range.h"
#include "svc/video/vrr_types.h"

namespace mister::svc::video {

enum class VrrKind : std::uint8_t { None, FreeSync, VesaForum, Fabric };

struct VrrPlan {
    VrrKind kind = VrrKind::None;
    VrrRange range{};
    std::optional<VrrHz> vesa_rate{};
    friend constexpr bool operator==(const VrrPlan&, const VrrPlan&) = default;
};

}
