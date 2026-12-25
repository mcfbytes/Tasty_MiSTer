// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/page_label.h"
#include "app/ui_page_kind.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "infra/tally.h"

namespace mister::app {

struct UiPageRecord {
    infra::Tally depth{};
    PageLabel top_id{};
    infra::Tally vis_publishes{};

    infra::Tally cell_refusals{};

    infra::Tally page_refusals{};

    infra::Tally button_levels{};
    infra::Tally button_edges{};
    infra::Tally button_longs{};
    infra::Tally button_injects{};
    infra::Tally button_core_resets{};

    infra::Tally button_actions{};
    std::uint32_t last_hold_ms = 0;

    std::uint32_t recent_build_us = 0;
    std::uint32_t recent_update_us_max = 0;

    infra::Tally lane_refusals{};
    infra::Tally lane_failures{};
    infra::Tally store_errors{};

    UiPageKind kind = UiPageKind::None;
    UiKeyOwner keys = UiKeyOwner::Menu;
};

using UiPageCell = xthread::Telemetry<UiPageRecord, SeatTag::Ui>;

}
