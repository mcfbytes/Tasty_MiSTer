// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

#include "infra/message_sum.h"
#include "infra/ordinal_rows.h"
#include "proto/bit_field.h"
#include "proto/item_table.h"
#include "proto/standard_item.h"
#include "proto/standard_item_row.h"

namespace mister::ui {

struct OptionHelpRow {
    proto::StandardItem item;
    std::string_view text;
};

inline constexpr std::array<OptionHelpRow, infra::ordinal(proto::StandardItem::kCount)> kOptionHelp{
    {
        {proto::StandardItem::PauseOnOsd, "Pauses the game while this menu is open."},
        {proto::StandardItem::SaveRow, "Writes the game's save to the card now."},
        {proto::StandardItem::AspectRatio,
         "The shape of the picture: the core's own, or stretched to fill."},
        {proto::StandardItem::Scandoubler,
         "Doubles the lines of a low-resolution picture for a VGA screen."},
    }
};
static_assert(
    infra::rows_are_ordinal(kOptionHelp, &OptionHelpRow::item),
    "kOptionHelp: one row per StandardItem, each naming its own item"
);

[[nodiscard]] constexpr std::optional<std::string_view> option_help_of(
    std::optional<proto::StandardItem> item
) noexcept {
    if (!item)
        return std::nullopt;
    return kOptionHelp[infra::ordinal(*item)].text;
}

inline constexpr std::array<proto::StandardItem, infra::ordinal(proto::StandardItem::kCount)>
    kStandardItems{
        {proto::StandardItem::PauseOnOsd,
         proto::StandardItem::SaveRow,
         proto::StandardItem::AspectRatio,
         proto::StandardItem::Scandoubler}
};

consteval bool standard_items_in_order() {
    for (std::size_t i = 0; i < kStandardItems.size(); ++i) {
        if (infra::ordinal(kStandardItems[i]) != i)
            return false;
    }
    return true;
}

static_assert(standard_items_in_order());

using StandardBits = std::array<std::optional<proto::BitField>, kStandardItems.size()>;

[[nodiscard]] inline StandardBits standard_bits_of(const proto::ItemTable& table) noexcept {
    StandardBits found{};
    for (const proto::StandardItem item : kStandardItems) {
        if (const std::optional<proto::ItemProbe> probe = proto::find_standard_item(table, item))
            found[infra::ordinal(item)] = probe->bits;
    }
    return found;
}

[[nodiscard]] constexpr std::optional<proto::StandardItem> standard_item_of(
    const StandardBits& found,
    proto::BitField bits
) noexcept {
    for (const proto::StandardItem item : kStandardItems) {
        if (found[infra::ordinal(item)] == bits)
            return item;
    }
    return std::nullopt;
}

[[nodiscard]] inline std::optional<proto::StandardItem> standard_item_of(
    const proto::ItemTable& table,
    proto::BitField bits
) noexcept {
    return standard_item_of(standard_bits_of(table), bits);
}

}
