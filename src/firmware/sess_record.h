// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/diag_counters.h"
#include "infra/json_name.h"
#include "main_sess_cells.h"
#include "record_ctx.h"
#include "sess_view.h"

namespace mister::fw {

struct SessRecord {
    static constexpr infra::JsonName kKey{"sess"};
    using View = SessView;

    MainSessCells sess;

    [[nodiscard]] std::optional<View> sample(const RecordCtx& ctx) const noexcept {
        const app::DiagCounters& dc = ctx.dc;
        const app::FallbackCounts fb = sess.fallbacks.sample().value;
        return View{
            .link = dc.link.diag_byte(),
            .core_shutdowns = dc.core_shutdowns,
            .recover_polls = infra::Tally{sess.recover_polls.get()},
            .stage_status_change = dc.stage_status_change,
            .status_reply_refusals = dc.status_reply_refusals,
            .last_error_code = dc.last_error_code,
            .last_error_site = dc.last_error_site,
            .last_error_detail = dc.last_error_detail,
            .prefetch_park_timeouts = dc.prefetch_park_timeouts,
            .pause_expiries = infra::Tally{sess.pause_expiries.get()},
            .stale_owner_steps = dc.stale_owner_steps,
            .start_answer_drops = dc.start_answer_drops,
            .save_write_failures = infra::Tally{sess.save_write_failures.get()},
            .start_timeouts = fb.start_timeouts,
            .front_end_asked = fb.front_end_asked,
            .front_end_failed = fb.front_end_failed,
            .core_abandons = dc.core_abandons,
            .ini_write_failures = infra::Tally{sess.ini_write_failures.get()},
            .info_poll_pushes = dc.info_poll_pushes,
            .open_saves_mounted = dc.open_saves_mounted,
            .open_save_refusals = dc.open_save_refusals,
            .off_link_op_refusals = dc.off_link_op_refusals,
            .off_link_op_overflows = dc.off_link_op_overflows,
            .off_link_windows = dc.off_link_windows,
            .off_link_cuts = dc.off_link_cuts,
            .off_link_refusals = dc.off_link_refusals,
            .ladder_asset_refusals = dc.ladder_asset_refusals,
            .session_refused_edges = dc.session_refused_edges,
            .core_refused_steps = dc.core_refused_steps,
            .whole_refusals = dc.whole_refusals,
            .whole_load_rounds = dc.whole_load_rounds,
            .whole_load_contended = dc.whole_load_contended,
            .late_closes = dc.late_closes
        };
    }
};

}
