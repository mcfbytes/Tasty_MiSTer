// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/log_rec.h"
#include "infra/decimal_text.h"
#include "infra/xthread/diag_log.h"

namespace mister::fw {

struct LogWords {
    infra::DecimalText a;
    infra::DecimalText b;
    std::optional<infra::DecimalText> site{};
};

void append_log_line(
    xthread::DiagLog& diag,
    app::LogRec::Kind k,
    const app::LogRec::Head& h,
    const LogWords& w
) noexcept;

}
