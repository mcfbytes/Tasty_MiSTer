// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/seat.h"
#include "proto/types.h"
#include "svc/types.h"
#include "svc/video/modeline.h"
#include "svc/video/vrr_knobs.h"
#include "svc/video/vrr_packets.h"
#include "svc/video/vrr_plan.h"
#include "svc/video/vrr_range.h"
#include "svc/video/vrr_situation.h"
#include "svc/video/vrr_types.h"

namespace mister::svc::video {

struct VrrCaps {
    std::optional<VrrRange> freesync{};
    std::optional<VrrRange> vesa{};
    friend constexpr bool operator==(const VrrCaps&, const VrrCaps&) = default;
};

[[nodiscard]] VrrCaps vrr_caps(std::span<const std::byte> edid) noexcept;

inline constexpr proto::ReplyMask kCoreVrrBit{0x0002};

[[nodiscard]] constexpr bool core_signals_vrr(ScalerCaps caps) noexcept {
    return caps.word().intersects(kCoreVrrBit);
}

[[nodiscard]] VrrPlan plan_vrr(
    const VrrKnobs& k,
    const VrrCaps& caps,
    const VrrSituation& at
) noexcept;

[[nodiscard]] constexpr bool vrr_on_wire(const VrrPlan& p, const VrrSituation& at) noexcept {
    return p.kind != VrrKind::None && !at.front_end && at.core_supports_vrr && !at.vsync_adjust;
}

[[nodiscard]] VrrPackets vrr_packets(const VrrPlan& plan, const Modeline& m) noexcept;

[[nodiscard]] Modeline vrr_stretch(const Modeline& m, VrrRange range) noexcept;

}
