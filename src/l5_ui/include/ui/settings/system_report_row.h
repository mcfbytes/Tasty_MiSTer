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

class SystemReportRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit SystemReportRow(std::string_view label) noexcept { (void)label_.assign(label); }

    app::hd::PageDescription::Row describe(const RowView& cx) const override;
    Transition select(const RowCx& cx) override;

private:
    enum class State : std::uint8_t { Idle, Refused, Saving };

    [[nodiscard]] std::string value_(const PageView& at) const;
    decltype(app::hd::PageDescription::Row::label) label_{};
    State state_ = State::Idle;
    std::string rel_;
    std::string saved_;

    infra::Tally armed_failures_{};
};

}
