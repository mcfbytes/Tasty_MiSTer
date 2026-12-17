// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/launcher/launcher_profile.h"
#include "infra/fixed_str.h"
#include "infra/xthread/telemetry.h"
#include "infra/prelude.h"
#include "infra/opt_ref.h"
#include "infra/serial.h"

namespace mister::app::launcher {

struct DemandGen {
    std::uint32_t v = 0;
    using serial_rule = infra::serial::ThroughZero<std::uint32_t>;

    [[nodiscard]] constexpr DemandGen next() const noexcept { return infra::serial::next(*this); }

    friend constexpr bool operator==(DemandGen, DemandGen) = default;
};

struct LauncherDemand {

    infra::OptRef<const LauncherProfile> profile{};
    FixedStr<256, StrFit::Reject> program{};
    DemandGen core_gen{};
    bool front_end = false;
    bool direct_video = false;

    bool scanout_core = false;
};

using LauncherDemandCell = xthread::Telemetry<LauncherDemand, SeatTag::Main>;

}
