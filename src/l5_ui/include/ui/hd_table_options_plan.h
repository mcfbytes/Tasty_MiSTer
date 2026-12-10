// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/reset_edge.h"
#include "proto/types.h"
#include "ui/browser_host.h"
#include "ui/hd_core_save_surface.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_gated_row.h"
#include "ui/hd_rows/hd_save_row.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "ui/hd_table_rows.h"
#include "ui/options_model.h"
#include "ui/options_surface.h"
#include "ui/saved_baseline.h"

namespace mister::app {
struct OptionTable;
}

namespace mister::cores {
struct OptionRow;
}

namespace mister::ui {

struct BuildEnv;
struct HdPlanInputs;
struct PageContext;

class HdTableOptionsPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdTableOptionsPlan(const HdPlanInputs& in);
    HdTableOptionsPlan(const HdTableOptionsPlan&) = delete;
    HdTableOptionsPlan& operator=(const HdTableOptionsPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCount pinned() const noexcept override;
    infra::Tally refusals() const noexcept override;
    [[nodiscard]] infra::Tally commands_published() const noexcept;

private:
    std::string title_;
    HdTableRows table_;
    HdCoreSaveSurface save_host_;
    HdSaveRow save_row_;
    HdSeparatorRow gap_;
    bool any_ = false;
    HdGatedRow gap_gate_{gap_, any_};
    HdGatedRow save_gate_{save_row_, any_};
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
