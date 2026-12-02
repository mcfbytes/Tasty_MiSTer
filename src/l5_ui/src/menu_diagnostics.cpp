// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/menu_diagnostics.h"

#include "ui/core_cell_mirror.h"
#include "ui/page_deadlines.h"
#include "ui/page_stack.h"
#include "ui/sdram_latch.h"
#include "ui/show_edge_latch.h"

namespace mister::ui {

MenuDiagnostics::Counters MenuDiagnostics::counters() const noexcept {
    const CoreCellMirror& m = w_.mirror;
    return Counters{
        .pump_calls = pumps_,
        .root_arms_refused = root_refusals_,
        .bootcore_cancels = bootcore_cancels_,
        .help_rearms = help_rearms_,
        .status_bar_paints = w_.deadlines.status_paints(),
        .info_refusals = info_refusals_,
        .progress_refusals = progress_refusals_,
        .page_refusals = w_.stack.page_refusals(),
        .close_refusals = close_refusals_,
        .invalidations = invalidations_,
        .show_edges = w_.show_latch.edges(),
        .overlay_trades = overlay_trades_,
        .progress_masked = progress_masked_,
        .bt_refusals = bt_refusals_,
        .sdram_ask_refusals = w_.sdram_latch.refusals(),
        .auto_pops = w_.deadlines.auto_pops(),
        .cell_refusals = m.cell_refusals(),
        .cheat_opens = m.cheat_opens(),
        .cheat_open_failures = m.cheat_open_failures(),
        .conf_str_reparses = m.conf_reparses(),
        .conf_str_parse_failures = m.conf_failures(),
        .conf_str_truncations = m.conf_truncations(),
        .status_cell_reads = m.status_reads(),
    };
}

}
