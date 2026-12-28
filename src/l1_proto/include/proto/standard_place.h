// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proto/item.h"
#include "proto/item_probe.h"
#include "proto/item_table.h"
#include "proto/types.h"

namespace mister::proto {

struct StandardPlace {
    ItemProbe probe{};
    ItemOrdinal item{};

    [[nodiscard]] Visibility visibility(const ItemTable& table, OsdMask mask) const noexcept {
        const auto row = table.table().find(item);
        return row ? evaluate(*row, mask) : Visibility{};
    }

    friend constexpr bool operator==(StandardPlace, StandardPlace) = default;
};

}
