// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/hd_osd_ask.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/settings/front_end_bg_door.h"
#include "ui/types.h"

namespace mister::ui {

struct HdPlanInputs;

struct FrontEndBgSheetState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    FrontEndBgSheetState() = default;
    FrontEndBgSheetState(const FrontEndBgSheetState&) = delete;
    FrontEndBgSheetState& operator=(const FrontEndBgSheetState&) = delete;

    class ModeRow final : public IStateRow<FrontEndBgSheetState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ModeRow(app::hd::FrontEndBg mode) noexcept : mode_(mode) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const FrontEndBgSheetState&,
            const RowView& cx
        ) const override;
        Transition select(FrontEndBgSheetState&, const RowCx& cx) override;

    private:
        app::hd::FrontEndBg mode_;
    };

    [[nodiscard]] static RowKey key_of_(app::hd::FrontEndBg mode) noexcept;
    [[nodiscard]] bool offered_(const PageView& at) const noexcept;
    FrontEndBgDoor door_{};
    infra::Tally refusals_{};
};

class FrontEndBgSheetPlan final : public HdRowPlan<FrontEndBgSheetState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    explicit FrontEndBgSheetPlan(const HdPlanInputs& in);
    FrontEndBgSheetPlan(const FrontEndBgSheetPlan&) = delete;
    FrontEndBgSheetPlan& operator=(const FrontEndBgSheetPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    std::optional<RowKey> preferred_focus(const PageView& at) const noexcept override;
    infra::Tally refusals() const noexcept override;
};

}
