// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "infra/error.h"
#include "infra/prelude.h"
#include "proto/bit_field.h"
#include "proto/item.h"
#include "proto/item_probe.h"
#include "proto/item_table.h"
#include "proto/standard_item_row.h"
#include "proto/standard_place.h"
#include "proto/types.h"

namespace mister::proto {

namespace detail {

[[nodiscard]] constexpr bool standard_value_is_on(std::string_view v) noexcept {
    return standard_label_matches(v, "on") || standard_label_matches(v, "yes");
}

[[nodiscard]] constexpr bool standard_value_is_off(std::string_view v) noexcept {
    return standard_label_matches(v, "off") || standard_label_matches(v, "no");
}

struct StandardValues {
    std::string_view first{};
    std::string_view second{};

    [[nodiscard]] constexpr bool off_then_on() const noexcept {
        return standard_value_is_off(first) && standard_value_is_on(second);
    }

    [[nodiscard]] constexpr bool on_then_off() const noexcept {
        return standard_value_is_on(first) && standard_value_is_off(second);
    }
};

inline constexpr FieldCount kToggleValues{2};

[[nodiscard]] constexpr std::optional<ItemProbe> standard_toggle_probe_of(
    BitField bits,
    FieldCount value_count,
    StandardValues values
) noexcept {
    if (bits.width != 1 || value_count != kToggleValues)
        return std::nullopt;
    if (values.off_then_on())
        return ItemProbe::of(bits, FieldValue{1});
    if (values.on_then_off())
        return ItemProbe::of(bits, FieldValue{});
    return std::nullopt;
}

[[nodiscard]] constexpr std::optional<ItemProbe> standard_choice_probe_of(
    BitField bits,
    FieldCount value_count,
    StandardValues values
) noexcept {
    if (!value_count.holds(FieldValue{1}))
        return std::nullopt;
    if (values.off_then_on() || values.on_then_off())
        return std::nullopt;
    return ItemProbe::of(bits, FieldValue{});
}

[[nodiscard]] constexpr std::optional<ItemProbe> standard_probe_of(
    ItemShape shape,
    BitField bits,
    FieldCount value_count,
    StandardValues values
) noexcept {
    switch (shape) {
        case ItemShape::Toggle:
            return standard_toggle_probe_of(bits, value_count, values);
        case ItemShape::Trigger:
            return std::nullopt;
        case ItemShape::Choice:
            return standard_choice_probe_of(bits, value_count, values);
    }
    return std::nullopt;
}

}

[[nodiscard]] inline std::optional<StandardPlace> place_standard_item(
    const ItemTable& table,
    StandardItem item
) noexcept {
    if (item == StandardItem::kCount)
        fatal(Error{Errc::not_found, ERR_SITE(), 0}, "place_standard_item: kCount is not an item");
    const StandardItemRow& row = kStandardItemRows[std::to_underlying(item)];
    const auto items = table.items();
    std::optional<StandardPlace> found;
    for (std::uint16_t i = 0; i < items.size(); ++i) {
        const Item& it = items[i];
        if (it.kind != ItemKind::Option || !it.bits.valid())
            continue;
        if (!detail::standard_row_matches(row, table.subfield(it, 1)))
            continue;
        const FieldCount value_count = FieldCount::saturating(
            it.subfield_count > 2 ? it.subfield_count - 2u : 0u
        );
        const std::optional<ItemProbe> probe = detail::standard_probe_of(
            row.shape,
            it.bits,
            value_count,
            {.first = table.subfield(it, 2), .second = table.subfield(it, 3)}
        );
        if (!probe)
            continue;
        if (found)
            return std::nullopt;
        found = StandardPlace{.probe = *probe, .item = ItemOrdinal{i}};
    }
    return found;
}

[[nodiscard]] inline std::optional<ItemProbe> find_standard_item(
    const ItemTable& table,
    StandardItem item
) noexcept {
    const std::optional<StandardPlace> place = place_standard_item(table, item);
    if (!place)
        return std::nullopt;
    return place->probe;
}

}
