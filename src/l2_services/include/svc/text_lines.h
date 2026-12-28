// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>

#include "infra/ascii.h"
#include "infra/seat.h"

namespace mister::svc {

class TextLines {
public:
    TASTY_SEAT_EXEMPT(component);

    explicit TextLines(std::string_view text) noexcept : rest_(text) {}

    [[nodiscard]] std::optional<std::string_view> next() noexcept {
        while (!rest_.empty()) {
            const std::size_t n = std::min(rest_.find_first_of(kLineEnds), rest_.size());
            const std::string_view line = infra::trim_start_matches(
                rest_.substr(0, n),
                infra::ascii_blank
            );
            rest_.remove_prefix(n);
            if (!line.empty() && line.front() != '#' && line.front() != ';')
                return line;
            if (!rest_.empty())
                rest_.remove_prefix(1);
        }
        return std::nullopt;
    }

    [[nodiscard]] std::string_view rest() const noexcept { return rest_; }

private:
    static constexpr std::string_view kLineEnds{"\0\r\n", 3};
    std::string_view rest_;
};

}
