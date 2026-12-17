// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/browser_session.h"
#include "ui/filter_row.h"
#include "ui/osd_tree.h"

namespace mister::ui {

class FilterSlotModeRow final : public FilterRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    constexpr FilterSlotModeRow(
        Id id,
        std::string_view label,
        Desk::VFilter slot,
        std::string_view off
    ) noexcept
        : FilterRow(id, label, RowKind::Value),
          slot_(slot),
          off_(off) {}

private:
    bool on_greyed(const Desk& desk) const override;
    std::string_view on_value(infra::OptRef<const Desk> desk) const override;
    bool on_stock_select(const Desk& desk) const override;
    bool on_stock_step(const Desk& desk, OsdTree tree) const override;
    std::optional<BrowserSession::Request> on_select(Desk& desk) const override;
    void on_step(Desk& desk, Desk::FileStep to) const override;

    Desk::VFilter slot_;
    std::string_view off_;
};

}
