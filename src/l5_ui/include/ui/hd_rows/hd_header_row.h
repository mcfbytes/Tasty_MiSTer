// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/row.h"

namespace mister::ui {

class HdHeaderRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdHeaderRow(std::string_view label) noexcept : label_(label) {}

    app::hd::PageDescription::Row describe(const RowView& cx) const override;
    Transition select(const RowCx& cx) override;

private:
    std::string label_;
};

}
