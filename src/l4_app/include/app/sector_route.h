// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "hal/sector_block.h"
#include "infra/cell_gen.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "proto/build_generation.h"
#include "proto/types.h"

namespace mister::app {

struct SectorRoute {

    static constexpr bool kCountsBindRefusals = true;
    bool bound = false;
    bool on_ocram = false;
    bool notices = false;
    infra::Tally served{};
    infra::Tally resends{};
    infra::Tally corrupted{};
    infra::Tally begin_lost{};
    hal::SectorBlock::Drops drops{};
    infra::Tally spurious{};
    infra::Tally revoked{};
    infra::Tally read_ahead{};
    std::uint32_t lat_max_us = 0;
    infra::Tally bind_refusals{};

    proto::BlockSlotMask cards_on_lw{};
    infra::Tally card_reads{};
    infra::Tally card_writes{};
    infra::Tally card_blanks{};
    infra::Tally card_creates{};
    infra::Tally card_discards{};
    infra::Tally card_fails{};
    infra::Tally card_misses{};
    std::uint32_t card_lat_max_us = 0;

    infra::Tally requests{};
    infra::Tally voided{};
    infra::Tally rebinds{};
    infra::Tally full{};
    infra::Tally ring_lost{};
    infra::Tally ring_faults{};

    infra::Tally mount_frames{};
    infra::Tally mount_requests{};
    infra::Tally mount_lost{};
    proto::BuildGeneration bind_gen{};
};

static_assert(std::is_trivially_copyable_v<SectorRoute>);
using SectorRouteCell = xthread::Telemetry<SectorRoute, SeatTag::Io>;

using SectorLeaseCell = xthread::Telemetry<infra::CellGen, SeatTag::Io>;

}
