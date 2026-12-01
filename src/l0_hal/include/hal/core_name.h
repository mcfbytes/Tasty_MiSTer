// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <string_view>

#include "infra/fixed_str.h"

namespace mister::hal {

class CoreName {
public:
    static constexpr std::size_t kMax = 64;

    [[nodiscard]] static constexpr std::optional<CoreName> of(std::string_view s) noexcept {
        if (s.empty() || s.size() > kMax || s.front() == '.')
            return std::nullopt;
        for (const char c : s) {
            const bool ok = (c >= 'a' && c <= 'z')
                || (c >= 'A' && c <= 'Z')
                || (c >= '0' && c <= '9')
                || c == '_'
                || c == '-'
                || c == '.';
            if (!ok)
                return std::nullopt;
        }
        CoreName n;
        (void)n.text_.assign(s);
        return n;
    }

    [[nodiscard]] std::string_view view() const noexcept { return text_.view(); }

    friend bool operator==(const CoreName&, const CoreName&) = default;

private:
    infra::FixedStr<kMax + 1, infra::StrFit::Reject> text_{};
};

}
