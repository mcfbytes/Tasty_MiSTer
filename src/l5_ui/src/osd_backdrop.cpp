// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/osd_backdrop.h"

#include <algorithm>

namespace mister::ui {

void OsdBackdrop::clear() noexcept {
    TASTY_SEAT_BODY(OsdBackdrop);
    for (auto& strip : rows_)
        strip.fill(0);
}

void OsdBackdrop::draw(proto::OsdRow row, std::span<const std::uint8_t> art) noexcept {
    TASTY_SEAT_BODY(OsdBackdrop);
    if (!kRows.covers(row))
        return;
    auto& strip = rows_[row];
    const std::size_t n = std::min(art.size(), strip.size());
    for (std::size_t column = 0; column < n; ++column)
        strip[column] |= art[column];
}

void OsdBackdrop::plot(Pixel at) noexcept {
    TASTY_SEAT_BODY(OsdBackdrop);

    constexpr std::array<std::uint8_t, 8> kLineBit{0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80};
    constexpr app::InfoSpan kRowLines = app::InfoSpan::of(proto::kOneOsdRow);
    const std::uint32_t above = at.line / kRowLines;
    const auto row = proto::OsdRow::saturating(above);
    if (!kRows.covers(row))
        return;
    const auto columns = at.column.past(std::span{rows_[row]});
    if (columns.empty())
        return;
    columns.front() |= (at.line - kRowLines * above).past(std::span{kLineBit}).front();
}

std::span<const std::uint8_t> OsdBackdrop::under(proto::OsdRow row) const noexcept {
    TASTY_SEAT_BODY(OsdBackdrop);
    if (!kRows.covers(row))
        return {};
    return rows_[row];
}

}
