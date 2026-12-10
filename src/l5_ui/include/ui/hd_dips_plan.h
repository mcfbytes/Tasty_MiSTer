// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_gated_row.h"
#include "ui/hd_rows/hd_save_row.h"
#include "ui/hd_table_options_plan.h"

namespace mister::app {
class DipTable;
}

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdDipsPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdDipsPlan(const HdPlanInputs& in);
    HdDipsPlan(const HdDipsPlan&) = delete;
    HdDipsPlan& operator=(const HdDipsPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCount pinned() const noexcept override;
    Footnote footnote(const IRow& focused) const override;
    infra::Tally refusals() const noexcept override;
    [[nodiscard]] infra::Tally commands_published() const noexcept;

private:
    class SwitchRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        SwitchRow(HdDipsPlan& plan, proto::DipRowIndex at) noexcept : plan_(plan), at_(at) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;
        Transition step(CycleDir dir, const RowCx& cx) override;

    private:
        HdDipsPlan& plan_;
        proto::DipRowIndex at_;
    };

    class RestoreAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit RestoreAction(HdDipsPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        HdDipsPlan& plan_;
    };

    class ApplyAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ApplyAction(HdDipsPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        HdDipsPlan& plan_;
    };

    [[nodiscard]] static proto::DipChoice stepped_(
        proto::DipChoice cur,
        proto::DipChoiceCount choices,
        CycleDir dir
    );
    void step_(proto::DipRowIndex at, CycleDir dir);
    void save_dips_();
    template <class A>
    void push_op_(const A& op);

    PageContext& ctx_;
    infra::OptRef<const app::DipTable> table_;
    proto::BindGeneration conf_gen_;
    infra::Tally refusals_{};
    infra::Tally published_{};
    RestoreAction restore_action_{*this};
    ApplyAction apply_action_{*this};
    HdAskRow restore_row_;
    HdAskRow apply_row_;
    HdCoreSaveSurface save_host_;
    HdSaveRow save_row_;
    bool any_ = false;
    HdGatedRow restore_gate_{restore_row_, any_};
    HdGatedRow apply_gate_{apply_row_, any_};
    HdGatedRow save_gate_{save_row_, any_};
    std::vector<SwitchRow> switches_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
