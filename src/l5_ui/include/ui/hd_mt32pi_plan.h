// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/hd_rewalk.h"
#include "ui/hd_table_options_plan.h"

namespace mister::ui {

struct HdPlanInputs;

class HdMt32PiPlan final : public IHdPlan, public IHdRewalk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdMt32PiPlan(const HdPlanInputs& in);
    HdMt32PiPlan(const HdMt32PiPlan&) = delete;
    HdMt32PiPlan& operator=(const HdMt32PiPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    [[nodiscard]] RowCount row_count() const override;
    [[nodiscard]] bool row_shown(RowIndex i, const PageView& at) const override;
    [[nodiscard]] std::optional<RowKey> row_key(RowIndex i) const override;
    [[nodiscard]] app::hd::PageDescription::Row row_describe(
        RowIndex i,
        const PageView& at
    ) const override;
    Transition row_select(RowIndex i, PageCall& at) override;
    Transition row_step(RowIndex i, CycleDir dir, PageCall& at) override;
    [[nodiscard]] std::optional<Transition> row_answer(
        const PopupAnswer& answer,
        PageCall& at
    ) override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
    infra::OptRef<IHdRewalk> rewalker() override;

    void rewalk(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) override;

private:
    HdTableRows table_;
};

}
