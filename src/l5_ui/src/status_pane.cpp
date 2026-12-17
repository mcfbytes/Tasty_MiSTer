// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_pane.h"

#include <chrono>
#include <string>
#include <string_view>

#include "infra/decimal_text.h"

namespace mister::ui {

std::string status_span_text(std::chrono::seconds span) {
    const auto days = std::chrono::duration_cast<std::chrono::days>(span);
    const auto hours = std::chrono::duration_cast<std::chrono::hours>(span - days);
    const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(span - days - hours);
    const auto join =
        [](auto big, std::string_view big_unit, auto small, std::string_view small_unit) {
            std::string out{infra::DecimalText{big.count()}.view()};
            out += big_unit;
            out += ' ';
            out += infra::DecimalText{small.count()}.view();
            out += small_unit;
            return out;
        };
    if (days.count() > 0)
        return join(days, "d", hours, "h");
    if (hours.count() > 0)
        return join(hours, "h", minutes, "m");
    return std::string{infra::DecimalText{minutes.count()}.view()} + 'm';
}

}
