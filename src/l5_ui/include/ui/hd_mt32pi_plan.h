// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <span>
#include <string_view>

#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/hd_table_options_plan.h"

namespace mister::ui {

struct HdPlanInputs;

class HdMt32PiPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdMt32PiPlan(const HdPlanInputs& in);
    HdMt32PiPlan(const HdMt32PiPlan&) = delete;
    HdMt32PiPlan& operator=(const HdMt32PiPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    infra::Tally refusals() const noexcept override;

private:
    HdTableRows table_;
};

}
