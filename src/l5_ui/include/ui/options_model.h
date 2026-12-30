// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/item_table.h"
#include "ui/build_env.h"
#include "ui/option_item.h"
#include "ui/types.h"

namespace mister::ui {

class OptionsModel {
    TASTY_SEAT_RESIDENT(Ui);

public:
    void build(const proto::ItemTable& table, const BuildEnv& env);

    std::span<const std::unique_ptr<OptionItem>> items() const noexcept { return items_; }

    infra::OptRef<OptionItem> item(RowIndex at) const noexcept {
        const auto row = RowSpan<const std::unique_ptr<OptionItem>>{items_}.find(at);
        return row ? infra::OptRef<OptionItem>{**row} : infra::OptRef<OptionItem>{};
    }

    RowCount selectable_count() const noexcept { return selectable_; }

    RowCount drawn_count() const noexcept { return drawn_; }

    MenuMask mask() const noexcept;

    RowCount rows_beyond_mask() const noexcept { return beyond_mask_; }

    infra::OptRef<const OptionItem> at_selectable(RowIndex index) const;

    bool empty_page() const noexcept { return drawn_.empty(); }

    bool flat() const noexcept { return flat_; }

    proto::SubmenuNo page() const noexcept { return page_; }

private:
    std::vector<std::unique_ptr<OptionItem>> items_;
    RowCount selectable_{};
    RowCount drawn_{};
    RowCount beyond_mask_{};
    proto::SubmenuNo page_{};
    bool flat_ = false;
};

}
