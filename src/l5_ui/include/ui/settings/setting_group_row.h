// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/row.h"
#include "ui/settings/setting_group.h"

namespace mister::ui {

class SettingGroupRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit SettingGroupRow(SettingGroup group, std::string_view value = {}) noexcept
        : group_(group) {
        (void)value_.assign(value);
    }

    bool shown(const RowView& cx) const override;
    std::optional<RowKey> key() const override;
    app::hd::PageDescription::Row describe(const RowView& cx) const override;
    Transition select(const RowCx& cx) override;

private:
    SettingGroup group_;
    decltype(app::hd::PageDescription::Row::value) value_{};
};

}
