// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_save_row.h"
#include "ui/hd_table_options_plan.h"

namespace mister::app {
class DipTable;
}

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdDipsState final {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdDipsState(proto::BindGeneration conf_gen);
    HdDipsState(const HdDipsState&) = delete;
    HdDipsState& operator=(const HdDipsState&) = delete;

    class SwitchRow final : public IStateRow<HdDipsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit SwitchRow(proto::DipRowIndex at) noexcept : at_(at) {}

        app::hd::PageDescription::Row describe(
            const HdDipsState&,
            const RowView& cx
        ) const override;
        Transition select(HdDipsState&, const RowCx& cx) override;
        Transition step(HdDipsState&, CycleDir dir, const RowCx& cx) override;

    private:
        proto::DipRowIndex at_;
    };

    class RestoreAction final : public IHdActionOf<HdDipsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Transition on_yes(HdDipsState& s, PageCall& at) override;
    };

    class ApplyAction final : public IHdActionOf<HdDipsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Transition on_yes(HdDipsState& s, PageCall& at) override;
    };

    [[nodiscard]] static proto::DipChoice stepped_(
        proto::DipChoice cur,
        proto::DipChoiceCount choices,
        CycleDir dir
    );
    void step_(proto::DipRowIndex index, CycleDir dir, PageCall& at);
    void save_dips_(PageCall& at);
    template <class A>
    void push_op_(const A& op, PageCall& at);
    proto::BindGeneration conf_gen_;
    infra::Tally refusals_{};
    HdCoreSaveSurface save_host_;
    bool any_ = false;
    enum class Gate : std::uint8_t { Any };

    [[nodiscard]] bool open(Gate) const noexcept { return any_; }

    [[nodiscard]] IOptionsSurface& desk() noexcept { return save_host_; }

    [[nodiscard]] const IOptionsSurface& desk() const noexcept { return save_host_; }
};

class HdDipsPlan final : public HdRowPlan<HdDipsState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    explicit HdDipsPlan(const HdPlanInputs& in);
    HdDipsPlan(const HdDipsPlan&) = delete;
    HdDipsPlan& operator=(const HdDipsPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    RowCount pinned() const noexcept override;
    infra::Tally refusals() const noexcept override;
};

}
