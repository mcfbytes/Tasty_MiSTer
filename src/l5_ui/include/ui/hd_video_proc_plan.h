// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "app/video_filter_desk.h"
#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/browser_host.h"
#include "ui/filter_row.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/hd_rows/hd_ask_row.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdVideoProcState final : public IBrowserHost, public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdVideoProcState(const HdPlanInputs& in);
    HdVideoProcState(const HdVideoProcState&) = delete;
    HdVideoProcState& operator=(const HdVideoProcState&) = delete;

    Transition on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) override;
    Transition on_cancel(PageCall& at) override;
    using Desk = app::VideoFilterDesk;

    class DeskRow final : public IStateRow<HdVideoProcState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit DeskRow(FilterRow::Id id) noexcept : id_(id) {}

        bool shown(const HdVideoProcState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdVideoProcState&,
            const RowView& cx
        ) const override;
        Transition select(HdVideoProcState&, const RowCx& cx) override;
        Transition step(HdVideoProcState&, CycleDir dir, const RowCx& cx) override;

    private:
        FilterRow::Id id_;
    };

    [[nodiscard]] infra::OptRef<Desk> desk_(const PageView& at) const noexcept;
    void step_(FilterRow::Id id, CycleDir dir, PageCall& at);
    Transition select_(FilterRow::Id id, const RowCx& cx, PageCall& at);
    infra::FixedStr<96, infra::StrFit::Clip> title_{};
    HdAskRow reset_ask_;
    FilterRow::Id picking_ = FilterRow::Id::Preset;
    infra::Tally refusals_{};
    AskId browsing_{};

    [[nodiscard]] Transition reset_yes_(PageCall& at);
};

class HdVideoProcPlan final : public HdRowPlan<HdVideoProcState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdVideoProcPlan(const HdPlanInputs& in);
    HdVideoProcPlan(const HdVideoProcPlan&) = delete;
    HdVideoProcPlan& operator=(const HdVideoProcPlan&) = delete;
    ~HdVideoProcPlan() override;
    PageId id() const override;
    std::string_view title() const override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
};

}
