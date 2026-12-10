// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/seat.h"
#include "ui/row.h"

namespace mister::ui {

struct PageContext;

class HdNoticeKeyRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdNoticeKeyRow(PageContext& ctx, IRow& row) noexcept : ctx_(ctx), row_(row) {}

    bool shown() const override;
    std::optional<RowKey> key() const override;
    app::hd::PageDescription::Row describe(const RowCx& cx) const override;
    Transition select(const RowCx& cx) override;
    Transition step(CycleDir dir, const RowCx& cx) override;

private:
    PageContext& ctx_;
    IRow& row_;
};

}
