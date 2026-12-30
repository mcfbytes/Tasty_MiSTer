// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/row.h"
#include "ui/types.h"

namespace mister::ui {

class VolumeRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    VolumeRow() = default;

    app::hd::PageDescription::Row describe(const RowView& cx) const override;
    Transition select(const RowCx& cx) override;
    Transition step(CycleDir dir, const RowCx& cx) override;

    [[nodiscard]] std::string classic_text(const PageView& at) const;
};

}
