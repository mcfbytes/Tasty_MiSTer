// SPDX-License-Identifier: GPL-3.0-or-later
#include "load_refusal_log.h"

#include "app/log_clock.h"
#include "app/log_lane.h"

#include "infra/decimal_text.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "log_line.h"

namespace mister::fw {

void append_load_refused(
    xthread::DiagLog& diag,
    const app::LogRec::LoadRefused& a,
    const app::LogRec::Head& h
) noexcept {
    append_log_line(
        diag,
        a.kKind,
        h,
        {.a = infra::DecimalText{infra::ordinal(a.why)}, .b = infra::DecimalText{0u}}
    );
}

void LoadRefusalLog::refused(hal::LoadRefusal why) noexcept {
    TASTY_SEAT_BODY(LoadRefusalLog);
    xthread::DiagLog diag;
    if (!diag.open(path_))
        return;
    append_load_refused(
        diag,
        app::LogRec::LoadRefused{.why = why},
        app::LogRec::Head{
            .sev = app::sev_of(app::LogRec::Kind::LoadRefused),
            .t = app::log_stamp(app::log_now())
        }
    );
}

}
