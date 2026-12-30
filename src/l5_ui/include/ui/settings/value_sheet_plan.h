// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/config/setting_edit.h"
#include "svc/config/setting_id.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/types.h"
#include "ui/settings/setting_choice.h"
#include "ui/settings/setting_format.h"

namespace mister::ui {

struct HdPlanInputs;

struct ValueSheetState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    ValueSheetState(const HdPlanInputs& in, svc::SettingId id);
    ValueSheetState(const ValueSheetState&) = delete;
    ValueSheetState& operator=(const ValueSheetState&) = delete;

    class ChoiceRow final : public IStateRow<ValueSheetState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ChoiceRow(RowIndex at) noexcept : at_(at) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const ValueSheetState&,
            const RowView& cx
        ) const override;
        Transition select(ValueSheetState&, const RowCx& cx) override;

    private:
        RowIndex at_;
    };

    class EndRow final : public IStateRow<ValueSheetState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        enum class Kind : std::uint8_t { Default, Reset };

        EndRow(Kind kind, RowKey::Ordinal at) noexcept : kind_(kind), at_(at) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const ValueSheetState&,
            const RowView& cx
        ) const override;
        Transition select(ValueSheetState&, const RowCx& cx) override;

    private:
        Kind kind_;
        RowKey::Ordinal at_;
    };

    [[nodiscard]] const SettingChoice& choice_(RowIndex at) const;
    [[nodiscard]] bool in_force_(RowIndex row, const PageView& at) const;

    Transition apply_(const svc::SettingEdit& edit, PageCall& at);
    svc::SettingId id_;
    SettingAccess access_;
    RowSpan<const SettingChoice> choices_;
    infra::Tally refusals_{};
};

class ValueSheetPlan final : public HdRowPlan<ValueSheetState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    ValueSheetPlan(const HdPlanInputs& in, svc::SettingId id);
    ValueSheetPlan(const ValueSheetPlan&) = delete;
    ValueSheetPlan& operator=(const ValueSheetPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    std::optional<RowKey> preferred_focus(const PageView& at) const noexcept override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
};

}
