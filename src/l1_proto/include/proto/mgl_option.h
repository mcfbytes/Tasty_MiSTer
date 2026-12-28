// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>

#include "infra/ascii.h"
#include "proto/item.h"
#include "proto/item_table.h"
#include "proto/status_edit.h"
#include "proto/types.h"

namespace mister::proto {

struct MglOptionText {
    std::string_view name{};
    std::string_view value{};
    std::string_view page{};
    bool only_default = false;
};

enum class MglOptionMiss : std::uint8_t { NoOption, Ambiguous, NoValue, kCount };

[[nodiscard]] constexpr bool mgl_label_is(std::string_view label, std::string_view want) noexcept {
    return infra::ieq(infra::trim_matches(label, " "), infra::trim_matches(want, " "));
}

[[nodiscard]] inline std::string_view page_title_of(
    const ItemTable& table,
    SubmenuNo page
) noexcept {
    std::string_view title{};
    if (page == kRootSubmenu)
        return title;
    for (const Item& it : table.items())
        if (it.declares_page && it.declared_page == page)
            title = table.subfield(it, 1);
    return title;
}

[[nodiscard]] inline std::expected<StatusEdit, MglOptionMiss> place_mgl_option(
    const ItemTable& table,
    const MglOptionText& option
) noexcept {
    std::optional<Item> match{};
    for (const Item& it : table.items()) {
        if (it.kind != ItemKind::Option)
            continue;
        if (!mgl_label_is(table.subfield(it, 1), option.name))
            continue;
        if (!option.page.empty()
            && (it.page == kRootSubmenu
                || !mgl_label_is(page_title_of(table, it.page), option.page)))
            continue;
        if (match)
            return std::unexpected(MglOptionMiss::Ambiguous);
        match = it;
    }
    if (!match)
        return std::unexpected(MglOptionMiss::NoOption);
    if (!match->bits.fits_status())
        return std::unexpected(MglOptionMiss::NoValue);

    constexpr unsigned kFirstValue = 2;
    for (unsigned n = kFirstValue; n < match->subfield_count; ++n) {
        if (!mgl_label_is(table.subfield(*match, n), option.value))
            continue;
        const FieldValue value{n - kFirstValue};
        if (!value.within(match->bits.slots()))
            break;
        return StatusEdit::field(match->bits, value);
    }
    return std::unexpected(MglOptionMiss::NoValue);
}

}
