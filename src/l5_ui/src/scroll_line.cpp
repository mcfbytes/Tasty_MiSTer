// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/scroll_line.h"

#include <array>
#include <cstdint>
#include <ratio>
#include <span>
#include <string_view>

#include "ui/types.h"

namespace mister::ui {

std::optional<ScrollLine::Frame> scrolled_name(
    const ScrollLine& line,
    proto::OsdRow row,
    std::chrono::nanoseconds held
) noexcept {
    constexpr std::chrono::milliseconds kHold{1000};
    using PixelStep = std::chrono::duration<std::uint32_t, std::centi>;
    constexpr std::size_t kGapCells = 10;
    constexpr proto::OsdColCount kOneCell{1};
    constexpr app::InfoSpan kCell = app::InfoSpan::of(kOneCell);
    if (!scrolls(line) || held < kHold)
        return std::nullopt;
    const app::InfoSpan moved{std::chrono::duration_cast<PixelStep>(held - kHold).count() + 1u};
    const std::uint32_t gone = moved / kCell;
    ScrollLine::Frame out{};
    out.row = row;
    (void)out.head.assign(line.head);
    out.shift = moved - kCell * gone;
    out.cells = line.max_len - kOneCell;
    std::array<char, 32> window{};
    const proto::OsdColCount beside = line.max_len
        - proto::OsdColCount::saturating(line.head.size());
    const std::span<char> shown = beside.first_of(std::span{window});
    std::size_t next = gone;
    for (char& cell : shown) {
        const std::size_t at = next++ % (line.name.size() + kGapCells);
        cell = at < line.name.size() ? line.name[at] : ' ';
    }
    (void)out.window.assign(std::string_view{shown.data(), shown.size()});
    return out;
}

}
