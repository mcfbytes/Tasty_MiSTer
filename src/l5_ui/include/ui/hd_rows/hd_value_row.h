// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/row.h"

namespace mister::ui {

class HdValueRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Value = decltype(app::hd::PageDescription::Row::value);

    struct Spec {
        std::string_view label;
        Value value;
    };

    explicit HdValueRow(const Spec& spec) noexcept : value_(spec.value) {
        (void)label_.assign(spec.label);
    }

    app::hd::PageDescription::Row describe(const RowView& cx) const override;

    Transition select(const RowCx& cx) override;

private:
    decltype(app::hd::PageDescription::Row::label) label_{};
    Value value_{};
};

}
