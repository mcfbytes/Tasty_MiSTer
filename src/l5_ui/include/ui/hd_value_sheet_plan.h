// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "proto/bit_field.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/row.h"
#include "ui/types.h"

namespace mister::ui {

struct HdSheetState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    HdSheetState() = default;
    HdSheetState(const HdSheetState&) = delete;
    HdSheetState& operator=(const HdSheetState&) = delete;

    class ValueRow final : public IStateRow<HdSheetState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ValueRow(proto::FieldValue value, std::string_view label, RowKey key)
            : value_(value),
              label_(label),
              key_(key) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const HdSheetState& s,
            const RowView& cx
        ) const override;
        Transition select(HdSheetState& s, const RowCx& cx) override;

    private:
        proto::FieldValue value_;
        std::string label_;
        RowKey key_;
    };

    struct Choice {
        proto::FieldValue value{};
        RowKey key;
    };

    [[nodiscard]] proto::FieldValue current_(const PageView& at) const;
    Transition pick_(proto::FieldValue value, PageCall& at);

    proto::BitField bits_{};
    std::string title_;
    std::vector<Choice> choices_;
};

class HdValueSheetPlan final : public HdRowPlan<HdSheetState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdValueSheetPlan(RowIndex item, const PageView& at);
    HdValueSheetPlan(const HdValueSheetPlan&) = delete;
    HdValueSheetPlan& operator=(const HdValueSheetPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;

    std::optional<RowKey> preferred_focus(const PageView& at) const noexcept override;

    bool remembers_focus() const noexcept override {
        TASTY_SEAT_BODY(HdValueSheetPlan);
        return false;
    }
};

}
