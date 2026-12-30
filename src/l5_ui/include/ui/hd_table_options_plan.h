// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/reset_edge.h"
#include "proto/types.h"
#include "ui/browser_host.h"
#include "ui/hd_core_save_surface.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_ask_row.h"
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
    RowCount pinned() const noexcept override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;

private:
    enum class Tail : std::uint8_t { Gap, Save };
    [[nodiscard]] std::optional<Tail> tail_(RowIndex i) const noexcept;

    std::string title_;
    HdTableRows table_;
    HdCoreSaveSurface save_host_;
    HdSaveRow save_row_{};
    HdSeparatorRow gap_{};
    bool any_ = false;
};

}
