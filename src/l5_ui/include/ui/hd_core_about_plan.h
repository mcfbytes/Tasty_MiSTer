// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/hd_value_row.h"

namespace mister::ui {

struct HdPlanInputs;

class HdCoreAboutPlan final : public HdRowPlan<HdPlanState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdCoreAboutPlan(const HdPlanInputs& in);
    HdCoreAboutPlan(const HdCoreAboutPlan&) = delete;
    HdCoreAboutPlan& operator=(const HdCoreAboutPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;

private:
    struct Line {
        std::string label;
        HdValueRow::Value value;
    };

    [[nodiscard]] static std::vector<Line> with_files_(
        const HdPlanInputs& in,
        std::vector<Line> lines
    );
};

}
