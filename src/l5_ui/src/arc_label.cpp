// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/arc_label.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

#include "infra/stock_scan.h"

namespace mister::ui {

std::string resolve_arc(std::string_view label, const std::string_view (&arc)[2]) {
    constexpr std::string_view kTags[] = {"[ARC1]", "[ARC2]"};
    constexpr unsigned kMaxDimension = 4095;
    std::size_t which = 0;
    while (which < std::size(kTags) && label != kTags[which])
        ++which;
    if (which == std::size(kTags))
        return std::string{label};

    const std::string_view s = arc[which];
    std::array<std::uint32_t, 2> terms{};
    const std::size_t read = infra::stock_scan::scan_u32s(s, ':', terms);
    const auto [x, y] = terms;
    if (read != terms.size() || x < 1 || x > kMaxDimension || y < 1 || y > kMaxDimension) {
        return std::string{};
    }
    return std::string{s};
}

}
