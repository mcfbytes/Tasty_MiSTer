// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "hal/entry_mask.h"
#include "hal/reset_counts.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "infra/prelude.h"

namespace mister::app {

struct BayCounts {
    TASTY_SEAT_RESIDENT(Main);
    infra::Tally builds{};
    infra::Tally bay_full{};
    infra::Tally frees{};
    infra::Tally window_refusals{};
    infra::Tally pad_grants{};
    infra::Tally pad_refusals{};
    infra::Tally lw_undiscovered_refusals{};
    infra::Tally lw_firewall_held_refusals{};

    infra::Tally pad_no_arm = {};
    infra::Tally sector_grants{};
    infra::Tally sector_refusals{};
    infra::Tally lease_holds{};
    infra::Tally lease_long_holds{};
    infra::Tally osd_grants{};
    infra::Tally osd_refusals{};
    infra::Tally card_grants{};
    infra::Tally card_refusals{};
    infra::Tally bridge_refusals{};
    infra::Tally sys_grants{};
    infra::Tally sys_refusals{};
    infra::Tally sys_pin_refusals{};
    std::uint32_t poll_retirements = 0;
    infra::Tally enables = {};
    infra::Tally enable_refusals = {};
    infra::Tally open_refusals = {};
    infra::Tally enable_lost = {};
    hal::EntryMask owned_last{};
    hal::ResetCounts resets_last{};

    infra::Tally ocram_hellos = {};
    infra::Tally ocram_armed = {};
    infra::Tally ocram_echoes = {};
    infra::Tally ocram_sessions = {};
    infra::Tally ocram_no_ring = {};
    infra::Tally ocram_refusals = {};
    infra::Tally ocram_drops = {};
    infra::Tally ocram_stopped = {};
    infra::Tally ocram_stop_misses = {};
    infra::Tally ocram_never_started = {};

    infra::Tally lane_grants = {};
    infra::Tally lane_refusals = {};
    infra::Tally lane_busy = {};
    infra::Tally ocram_lost = {};
};

static_assert(std::is_trivially_copyable_v<BayCounts>);
using BayCountsCell = xthread::Telemetry<BayCounts, SeatTag::Main>;

}
