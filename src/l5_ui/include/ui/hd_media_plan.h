// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/save_trigger.h"
#include "proto/types.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/hd_rewalk.h"
#include "ui/hd_page0_walk.h"
#include "ui/place_facts.h"
#include "ui/slot_focus.h"

namespace mister::ui {

class NowPlaying;
class OptionItem;
struct CoreVerbs;
struct HdPlanInputs;
struct PageContext;

struct HdMediaState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdMediaState(const HdPlanInputs& in);
    HdMediaState(const HdMediaState&) = delete;
    HdMediaState& operator=(const HdMediaState&) = delete;

    class SlotRow final : public IStateRow<HdMediaState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        SlotRow(RowIndex slot, proto::FileRowId row) noexcept : slot_(slot), row_(row) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const HdMediaState&,
            const RowView& cx
        ) const override;
        Transition select(HdMediaState&, const RowCx& cx) override;

    private:
        RowIndex slot_;
        proto::FileRowId row_;
    };

    class SaveMemoryRow final : public IStateRow<HdMediaState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdMediaState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdMediaState&,
            const RowView& cx
        ) const override;
        Transition select(HdMediaState&, const RowCx& cx) override;
    };

    [[nodiscard]] app::hd::PageDescription::Row slot_row_(
        const OptionItem& it,
        proto::FileRowId row,
        const PageView& at
    ) const;
    Transition save_memory_(PageCall& at);
    const bool front_end_;
    const PlaceFacts facts_;
    proto::BindGeneration conf_gen_{};
    HdPage0Walk page0_;
    std::optional<proto::SaveTrigger> save_{};
    bool save_asked_ = false;
    infra::Tally refusals_{};
};

class HdMediaPlan final : public HdRowPlan<HdMediaState>, public IHdRewalk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdMediaPlan(const HdPlanInputs& in);
    HdMediaPlan(const HdMediaPlan&) = delete;
    HdMediaPlan& operator=(const HdMediaPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    infra::OptRef<IHdRewalk> rewalker() override;
    void rewalk(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) override;
    infra::Tally refusals() const noexcept override;

private:
    void walk_(const proto::ItemTable& table, const BuildEnv& env, PageCall& at);
};

}
