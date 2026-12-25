// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>

#include "cores/stock_scan.h"
#include "cores/types.h"
#include "infra/ascii.h"

namespace mister::app {

template <class Take>
void for_each_baud(std::string_view token, Take&& take) noexcept {
    constexpr std::size_t kKeywordLen = 4;
    constexpr std::size_t kTokenMax = 10;

    std::size_t p = 0;
    const std::size_t n = token.size();

    if (n >= kKeywordLen) {
        const std::string_view keyword = token.substr(0, kKeywordLen);
        if (infra::ieq(keyword, "uart") || infra::ieq(keyword, "midi"))
            p = kKeywordLen;
    }

    for (std::size_t i = 0; i < kTokenMax && p < n; ++i) {

        const cores::stock_scan::Scan scanned = cores::stock_scan::scan_ul(
            token.substr(p),
            cores::stock_scan::Radix::Dec
        );
        p += scanned.used;

        std::optional<std::string_view> label{};
        if (p < n && token[p] == '(') {
            ++p;

            const std::size_t end = std::min(token.find_first_of(";:),", p), n);
            label = token.substr(p, end - p);
            p = end;
            if (p < n && token[p] == ')')
                ++p;
        }
        if (p < n && token[p] == ':')
            ++p;
        take(i, cores::BaudRate{scanned.value}, label);
    }
}

}
