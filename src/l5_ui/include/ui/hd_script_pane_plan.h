// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "app/script_output.h"
#include "app/types.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/row.h"
#include "ui/script_request.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdScriptPaneState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdScriptPaneState(ScriptRequest script);
    HdScriptPaneState(const HdScriptPaneState&) = delete;
    HdScriptPaneState& operator=(const HdScriptPaneState&) = delete;

    static constexpr RowCount kWindowLines = RowCount::truncating(
                                                 app::hd::PageDescription::kMaxRows
                                             )
        - kOneRow;

    class LineRow final : public IStateRow<HdScriptPaneState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit LineRow(RowIndex slot) noexcept : slot_(slot) {}

        bool shown(const HdScriptPaneState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdScriptPaneState&,
            const RowView& cx
        ) const override;
        Transition select(HdScriptPaneState&, const RowCx& cx) override;

    private:
        RowIndex slot_;
    };

    class ActionRow final : public IStateRow<HdScriptPaneState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        app::hd::PageDescription::Row describe(
            const HdScriptPaneState&,
            const RowView& cx
        ) const override;
        Transition select(HdScriptPaneState&, const RowCx& cx) override;
    };

    [[nodiscard]] bool started_() const noexcept {
        return shown_.state != app::ScriptOutput::State::Idle;
    }

    [[nodiscard]] RowCount window_() const noexcept;
    Transition stop_(PageCall& at);
    ScriptRequest script_;

    proto::CorrelationTag run_{};

    app::ScriptOutput shown_{};

    app::ScriptOutput sample_{};
    app::ScriptOutputCell::Reader reader_{};

    bool broken_ = false;

    bool adopted_ = false;
    infra::Tally refusals_{};
};

class HdScriptPanePlan final : public HdRowPlan<HdScriptPaneState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    static constexpr RowCount kWindowLines = HdScriptPaneState::kWindowLines;
    HdScriptPanePlan(const HdPlanInputs& in, ScriptRequest script);
    HdScriptPanePlan(const HdScriptPanePlan&) = delete;
    HdScriptPanePlan& operator=(const HdScriptPanePlan&) = delete;
    ~HdScriptPanePlan() override;
    PageId id() const override;
    std::string_view title() const override;

    RowCount pinned() const noexcept override;

    [[nodiscard]] bool remembers_focus() const noexcept override {
        TASTY_SEAT_BODY(HdScriptPanePlan);
        return false;
    }

    Transition on_tick(PageCall& at) override;

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(HdScriptPanePlan);
        return state_.refusals_;
    }

private:
    class ErrorRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        app::hd::PageDescription::Row describe(const RowView& cx) const override;
        Transition select(const RowCx& cx) override;
    };

    void build_();
};

}
