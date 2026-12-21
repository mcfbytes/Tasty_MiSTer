// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/row.h"
#include "infra/tally.h"

namespace mister::ui {

struct PageContext;

class SystemReportRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    SystemReportRow(std::string_view label, PageContext& ctx) noexcept : ctx_(ctx) {
        (void)label_.assign(label);
    }

    app::hd::PageDescription::Row describe(const RowCx& cx) const override;
    Transition select(const RowCx& cx) override;

private:
    enum class State : std::uint8_t { Idle, Refused, Saving };

    [[nodiscard]] std::string value_() const;

    PageContext& ctx_;
    decltype(app::hd::PageDescription::Row::label) label_{};
    State state_ = State::Idle;
    std::string rel_;
    std::string saved_;

    infra::Tally armed_failures_{};
};

}
