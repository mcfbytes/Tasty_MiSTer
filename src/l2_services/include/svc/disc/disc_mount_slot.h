// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/path_text.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/disc/disc_rules.h"
#include "svc/disc/disc_mounter.h"
#include "svc/types.h"

namespace mister::svc::disc {

inline constexpr std::size_t kDiscPathCap = infra::kPathMax;

inline constexpr std::size_t kDiscMountDepth = 2;

struct DiscMountSlot {
    TASTY_SEAT_MEDIATOR(Any, Any);

    FixedStr<kDiscPathCap, StrFit::Reject> path{};

    infra::OptRef<const CuePolicy> policy{};

    infra::OptRef<const IDiscRules> rules{};
    DiscMountGen gen{};
    DiscOp op = DiscOp::Mount;
    DiscMountAnswer answer{};
};

static_assert(std::is_trivially_copyable_v<DiscMountSlot>);

}
