// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "app/load_choice_ask.h"
#include "cores/load_choice.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdChoiceListPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdChoiceListPlan(const HdPlanInputs& in);
    HdChoiceListPlan(const HdChoiceListPlan&) = delete;
    HdChoiceListPlan& operator=(const HdChoiceListPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    infra::Tally refusals() const noexcept override;
    [[nodiscard]] infra::Tally commands_published() const noexcept;

private:
    class ChoiceRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ChoiceRow(HdChoiceListPlan& plan, cores::LoadChoice choice, std::string_view label) noexcept
            : plan_(plan),
              choice_(choice),
              label_(label) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdChoiceListPlan& plan_;
        cores::LoadChoice choice_;
        std::string_view label_;
    };

    Transition pick_(cores::LoadChoice choice);

    PageContext& ctx_;

    app::LoadChoiceAsk ask_{};
    std::string title_;
    std::vector<ChoiceRow> rows_;
    std::vector<std::reference_wrapper<IRow>> refs_;
    infra::Tally refusals_{};
    infra::Tally published_{};
};

}
