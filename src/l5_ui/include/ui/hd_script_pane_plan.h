// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "app/script_output.h"
#include "app/types.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/row.h"
#include "ui/script_request.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdScriptPanePlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr RowCount kWindowLines = RowCount::truncating(
                                                 app::hd::PageDescription::kMaxRows
                                             )
        - kOneRow;

    HdScriptPanePlan(const HdPlanInputs& in, ScriptRequest script);
    HdScriptPanePlan(const HdScriptPanePlan&) = delete;
    HdScriptPanePlan& operator=(const HdScriptPanePlan&) = delete;
    ~HdScriptPanePlan() override;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;

    RowCount pinned() const noexcept override;
    Footnote footnote(const IRow& focused) const override;

    [[nodiscard]] bool remembers_focus() const noexcept override {
        TASTY_SEAT_BODY(HdScriptPanePlan);
        return false;
    }

    Transition on_tick() override;

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(HdScriptPanePlan);
        return refusals_;
    }

private:
    class LineRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        LineRow(const HdScriptPanePlan& plan, RowIndex slot) noexcept : plan_(plan), slot_(slot) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        const HdScriptPanePlan& plan_;
        RowIndex slot_;
    };

    class ActionRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ActionRow(HdScriptPanePlan& plan) noexcept : plan_(plan) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdScriptPanePlan& plan_;
    };

    class ErrorRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;
    };

    void build_();

    [[nodiscard]] bool started_() const noexcept {
        return shown_.state != app::ScriptOutput::State::Idle;
    }

    [[nodiscard]] RowCount window_() const noexcept;
    Transition stop_();

    PageContext& ctx_;
    ScriptRequest script_;

    proto::CorrelationTag run_{};

    app::ScriptOutput shown_{};

    app::ScriptOutput sample_{};
    app::ScriptOutputCell::Reader reader_{};

    bool broken_ = false;

    bool adopted_ = false;
    infra::Tally refusals_{};
    std::vector<std::unique_ptr<IRow>> rows_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
