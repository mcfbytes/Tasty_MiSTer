// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "infra/ascii.h"
#include "infra/parse_int.h"
#include "infra/wrapping.h"

namespace mister::svc::detail {

constexpr std::optional<std::uint32_t> scan_hex8(std::string_view f) noexcept {
    const auto hex_val = [](char c) -> int {
        const std::optional<std::uint8_t> d = infra::digit_value(c, infra::Radix::Hex);
        return d ? *d : -1;
    };

    std::size_t i = 0;
    while (i < f.size() && infra::ascii_space(f[i]))
        ++i;

    std::size_t budget = 8;
    bool negate = false;
    if (i < f.size() && (f[i] == '+' || f[i] == '-')) {
        negate = (f[i] == '-');
        ++i;
        --budget;
    }

    if (budget >= 2 && i + 1 < f.size() && f[i] == '0' && (f[i + 1] == 'x' || f[i + 1] == 'X')) {
        if (budget < 3 || i + 2 >= f.size() || hex_val(f[i + 2]) < 0)
            return std::nullopt;
        i += 2;
        budget -= 2;
    }

    std::uint32_t v = 0;
    std::size_t digits = 0;
    while (budget != 0 && i < f.size()) {
        const int d = hex_val(f[i]);
        if (d < 0)
            break;
        v = static_cast<std::uint32_t>(v * 16u + static_cast<std::uint32_t>(d));
        ++digits;
        ++i;
        --budget;
    }
    if (digits == 0)
        return std::nullopt;
    return negate ? infra::wrapping_neg(v) : v;
}

}
