// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/row.h"

namespace mister::ui {

class HdHeaderRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdHeaderRow(std::string_view label) noexcept : label_(label) {}

    app::hd::PageDescription::Row describe(const RowCx&) const override;
    Transition select(const RowCx&) override;

private:
    std::string_view label_;
};

}
