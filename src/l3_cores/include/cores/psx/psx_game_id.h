// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::cores::psx {

struct PsxGameId {
    TASTY_SEAT_EXEMPT(component);
    static constexpr std::size_t kChars = 11;
    FixedStr<kChars, StrFit::Clip> text{};

    [[nodiscard]] std::string_view view() const noexcept { return text.view(); }

    [[nodiscard]] bool empty() const noexcept { return text.empty(); }

    void clear() noexcept { text.clear(); }

    void assign(std::span<const std::uint8_t> hit, std::size_t raw_len) noexcept {
        text.clear();
        const std::size_t n = raw_len > kChars ? kChars : raw_len;
        const bool full = raw_len == kChars;
        for (std::size_t i = 0; i < n; ++i) {

            if (full && i == 8 && hit[i] == '.')
                continue;
            const char c = full && i == 4 && hit[i] == '_' ? '-' : static_cast<char>(hit[i]);
            (void)text.append(std::string_view{&c, 1});
        }
    }
};

}
