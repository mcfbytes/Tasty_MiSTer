// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "app/hd/page_description.h"
#include "app/slot_occupancy.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/hd_rewalk.h"
#include "ui/hd_page0_walk.h"
#include "ui/options_model.h"
#include "ui/placer.h"
#include "ui/slot_focus.h"
#include "ui/slot_pick_host.h"
#include "ui/types.h"
#include "svc/types.h"

namespace mister::ui {

class NowPlaying;
class OptionItem;
struct CoreVerbs;
struct HdPlanInputs;
struct PageContext;

struct HdSlotSheetState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdSlotSheetState(const HdPlanInputs& in);
    HdSlotSheetState(const HdSlotSheetState&) = delete;
    HdSlotSheetState& operator=(const HdSlotSheetState&) = delete;

    class HeldRow final : public IStateRow<HdSlotSheetState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdSlotSheetState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdSlotSheetState&,
            const RowView& cx
        ) const override;
        Transition select(HdSlotSheetState&, const RowCx& cx) override;
    };

    class ChooseRow final : public IStateRow<HdSlotSheetState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdSlotSheetState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdSlotSheetState&,
            const RowView& cx
        ) const override;
        Transition select(HdSlotSheetState&, const RowCx& cx) override;
    };

    class RecentFilesRow final : public IStateRow<HdSlotSheetState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdSlotSheetState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdSlotSheetState&,
            const RowView& cx
        ) const override;
        Transition select(HdSlotSheetState&, const RowCx& cx) override;
    };

    class EjectRow final : public IStateRow<HdSlotSheetState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdSlotSheetState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdSlotSheetState&,
            const RowView& cx
        ) const override;
        Transition select(HdSlotSheetState&, const RowCx& cx) override;
    };

    class ForgetRow final : public IStateRow<HdSlotSheetState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdSlotSheetState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdSlotSheetState&,
            const RowView& cx
        ) const override;
        Transition select(HdSlotSheetState&, const RowCx& cx) override;
    };

    void walk_(const proto::ItemTable& table, const BuildEnv& env, PageCall& at);

    [[nodiscard]] bool has_slot_() const noexcept {
        return slot_.has_value() && picks_.has_value();
    }

    [[nodiscard]] bool ejectable_(const PageView& at) const;

    [[nodiscard]] std::optional<app::SlotHolding> held_(const PageView& at) const;
    Transition forget_(PageCall& at);
    const bool front_end_;
    const std::optional<proto::FileRowId> focus_;
    SlotPickHost::Env env_;
    HdPage0Walk page0_;
    std::optional<SlotPickHost> picks_;
    infra::OptRef<const OptionItem> slot_{};
    std::string title_;
    bool has_recent_ = false;
    infra::Tally refusals_{};
};

class HdSlotSheetPlan final : public HdRowPlan<HdSlotSheetState>, public IHdRewalk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdSlotSheetPlan(const HdPlanInputs& in);
    HdSlotSheetPlan(const HdSlotSheetPlan&) = delete;
    HdSlotSheetPlan& operator=(const HdSlotSheetPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    infra::OptRef<IHdRewalk> rewalker() override;
    void rewalk(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
};

}
