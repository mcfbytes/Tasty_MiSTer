// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/replay/replay_play.h"

#include "infra/xthread/diag_log.h"
#include "infra/prelude.h"

namespace mister::app::replay {

void ReplayPlay::PowerOnAsk::note(CorrelationTag tag, Errc why) noexcept {
    if (tag == kUncaused)
        return;
    for (Part* const part : {&image, &event})
        if (part->tag == tag)
            part->refused = why;
}

void log_end(xthread::DiagLog& diag, const ReplayStatus& s, const ReplayPlay::Run& run) noexcept {
    diag.appendf(
        "{\"t\":\"tas\",\"k\":\"end\",%s,\"tries\":%u}",
        format_replay_status(s).c_str(),
        run.tries
    );
}

}
