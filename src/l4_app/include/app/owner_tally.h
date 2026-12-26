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

    infra::Tally reboot_refusals{};
    infra::Tally companion_walks{};
    infra::Tally companion_skips{};

    infra::Tally companion_attach_refusals{};

    infra::Tally manifest_errors{};

    infra::Tally loads_refused_busy{};

    infra::Tally belt_offers_refused{};

    infra::Tally savestate_refusals{};

    infra::Tally savestate_hold_expiries{};

    infra::Tally save_load_expiries{};
    infra::Tally order_refusals{};

    infra::Tally stale_events{};
    infra::Tally core_make_refusals{};

    infra::Tally ui_request_unhandled{};
    infra::Tally ui_request_misrouted{};

    infra::Tally link_event_unhandled{};
    infra::Tally link_event_misrouted{};

    infra::Tally fabric_wedges{};

    infra::Tally failed_before_run{};

    xthread::Counter mgl_row0{};

    infra::Tally files_loaded{};
    infra::Tally start_assets_ordered{};

    infra::Tally remembered_ordered{};
    infra::Tally remembered_missed{};
    infra::Tally files_failed{};

    infra::Tally addons_sent{};
    infra::Tally addons_missing{};

    infra::Tally ram_images_sent{};
    infra::Tally ram_images_declined{};

    infra::Tally images_sized{};

    infra::Tally config_saves{};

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

    infra::Tally memsz_unmeasured{};

    infra::Tally sdram_write_failures{};
    infra::Tally op_drops{};
    infra::Tally identities_ok{};
    infra::Tally identities_fail{};

    infra::Tally identity_intern_refusals{};

    infra::Tally uart_intern_refusals{};

    infra::Tally ladders_run{};
    infra::Tally ladder_failures{};

    infra::Tally resets_ordered{};

    infra::Tally open_saves_armed{};
    infra::Tally open_saves_skipped{};

    infra::Tally sidecars_sent{};
    infra::Tally sidecar_failures{};

    infra::Tally start_chains_stepped{};
};

}
