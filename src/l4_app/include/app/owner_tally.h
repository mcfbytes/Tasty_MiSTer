// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/doorbell_cell.h"
#include "app/fallback_counts.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/telemetry.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"

namespace mister::app {

struct OwnerTally {
    TASTY_SEAT_RESIDENT(Main);

    FallbackCounts fallbacks{};
    xthread::Telemetry<FallbackCounts, SeatTag::Main> fallback_cell{};
    DoorbellStatsCell doorbell{};

    std::uint32_t reboot_refusals = 0;
    std::uint32_t companion_walks = 0;
    std::uint32_t companion_skips = 0;

    std::uint32_t companion_attach_refusals = 0;

    std::uint32_t manifest_errors = 0;

    std::uint32_t loads_refused_busy = 0;

    std::uint32_t belt_offers_refused = 0;

    std::uint32_t savestate_refusals = 0;

    std::uint32_t savestate_hold_expiries = 0;
    std::uint32_t order_refusals = 0;

    std::uint32_t stale_events = 0;
    std::uint32_t core_make_refusals = 0;

    std::uint32_t ui_request_unhandled = 0;
    std::uint32_t ui_request_misrouted = 0;

    std::uint32_t link_event_unhandled = 0;
    std::uint32_t link_event_misrouted = 0;

    std::uint32_t fabric_wedges = 0;

    infra::Tally failed_before_run{};

    xthread::Counter mgl_row0{};

    std::uint32_t files_loaded = 0;
    std::uint32_t start_assets_ordered = 0;

    std::uint32_t remembered_ordered = 0;
    std::uint32_t remembered_missed = 0;
    std::uint32_t files_failed = 0;

    std::uint32_t addons_sent = 0;
    std::uint32_t addons_missing = 0;

    std::uint32_t ram_images_sent = 0;
    std::uint32_t ram_images_declined = 0;

    std::uint32_t images_sized = 0;

    std::uint32_t config_saves = 0;

    xthread::Counter save_write_failures{};

    xthread::Counter settings_written{};
    xthread::Counter settings_written_shadowed{};
    xthread::Counter settings_unchanged{};
    xthread::Counter settings_refused_stale{};
    xthread::Counter settings_refused_verify{};
    xthread::Counter settings_refused_range{};
    xthread::Counter settings_refused_unwired{};
    xthread::Counter settings_refused_scope{};
    xthread::Counter settings_write_failed{};

    xthread::Counter host_edits_written{};
    xthread::Counter host_edits_unchanged{};
    xthread::Counter host_edits_refused_absent{};
    xthread::Counter host_edits_refused_value{};
    xthread::Counter host_edits_write_failed{};

    xthread::Counter autosave_probe_refusals{};
    xthread::Counter autosave_probes_ordered{};

    xthread::Counter ini_switch_absent{};

    std::uint32_t memsz_unmeasured = 0;

    std::uint32_t sdram_write_failures = 0;
    std::uint32_t op_drops = 0;
    std::uint32_t identities_ok = 0;
    std::uint32_t identities_fail = 0;

    std::uint32_t identity_intern_refusals = 0;

    infra::Tally uart_intern_refusals{};

    std::uint32_t ladders_run = 0;
    std::uint32_t ladder_failures = 0;

    std::uint32_t resets_ordered = 0;

    std::uint32_t open_saves_armed = 0;
    std::uint32_t open_saves_skipped = 0;

    infra::Tally sidecars_sent{};
    infra::Tally sidecar_failures{};

    infra::Tally start_chains_stepped{};
};

}
