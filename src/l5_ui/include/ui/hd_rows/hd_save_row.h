// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/seat.h"
#include "ui/row.h"

namespace mister::ui {

class HdSaveRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    std::optional<RowKey> key() const override;
    app::hd::PageDescription::Row describe(const RowView& cx) const override;
    Transition select(const RowCx& cx) override;
};

}
