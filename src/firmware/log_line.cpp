// SPDX-License-Identifier: GPL-3.0-or-later
#include "log_line.h"

namespace mister::fw {

void append_log_line(
    xthread::DiagLog& diag,
    app::LogRec::Kind k,
    const app::LogRec::Head& h,
    const LogWords& w
) noexcept {
    const bool sited = w.site.has_value();
    diag.appendf(
        "{\"t\":\"log\",\"k\":%u,\"sev\":%u,\"ts\":%llu,\"a\":%s,\"b\":%s%s%s}",
        static_cast<unsigned>(k),
        static_cast<unsigned>(h.sev),
        static_cast<unsigned long long>(h.t.count()),
        w.a.c_str(),
        w.b.c_str(),
        sited ? ",\"site\":" : "",
        sited ? w.site->c_str() : ""
    );
}

}
