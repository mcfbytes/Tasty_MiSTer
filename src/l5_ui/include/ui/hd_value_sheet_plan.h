// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "ui/hd_plan.h"
#include "ui/row.h"
#include "ui/types.h"
#include "ui/value_sheet.h"

namespace mister::ui {

class IOptionsSurface;
class OptionItem;

class HdValueSheetPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdValueSheetPlan(IOptionsSurface& surface, const OptionItem& item, IValueSheet& sheet);
    HdValueSheetPlan(const HdValueSheetPlan&) = delete;
    HdValueSheetPlan& operator=(const HdValueSheetPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCx row_cx() const override;

    std::optional<RowKey> preferred_focus() const noexcept override;

    bool remembers_focus() const noexcept override {
        TASTY_SEAT_BODY(HdValueSheetPlan);
        return false;
    }

private:
    class ValueRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ValueRow(
            HdValueSheetPlan& plan,
            proto::FieldValue value,
            std::string_view label,
            RowKey key
        ) noexcept
            : plan_(plan),
              value_(value),
              label_(label),
              key_(key) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

        [[nodiscard]] proto::FieldValue value() const noexcept { return value_; }

    private:
        HdValueSheetPlan& plan_;
        proto::FieldValue value_;
        std::string_view label_;
        RowKey key_;
    };

    [[nodiscard]] proto::FieldValue current_() const;
    Transition pick_(proto::FieldValue value);

    IOptionsSurface& surface_;
    const OptionItem& item_;
    IValueSheet& sheet_;
    std::string title_;
    std::vector<ValueRow> values_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
