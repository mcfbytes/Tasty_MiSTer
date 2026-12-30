// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/confirm_lines.h"

namespace mister::ui {

RowCount ConfirmLines::size() const noexcept {
    TASTY_SEAT_BODY(ConfirmLines);
    if (const ConfirmBody* const built = std::get_if<ConfirmBody>(&lines_))
        return built->size();
    if (const auto* const owned = std::get_if<std::vector<std::string>>(&lines_))
        return RowCount::truncating(owned->size());
    const auto* const table = std::get_if<std::span<const std::string_view>>(&lines_);
    return table != nullptr ? RowCount::truncating(table->size()) : RowCount{};
}

std::string_view ConfirmLines::operator[](RowIndex at) const noexcept {
    TASTY_SEAT_BODY(ConfirmLines);
    if (const ConfirmBody* const built = std::get_if<ConfirmBody>(&lines_))
        return built->line(at);
    if (const auto* const owned = std::get_if<std::vector<std::string>>(&lines_))
        return RowSpan<const std::string>{std::span<const std::string>{*owned}}[at];
    const auto* const table = std::get_if<std::span<const std::string_view>>(&lines_);
    if (table == nullptr)
        return {};
    return RowSpan<const std::string_view>{*table}[at];
}

}
