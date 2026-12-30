// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "cores/types.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/config_slots_mode.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/hd_rows/hd_header_row.h"

namespace mister::app {
struct ConfigSlotTable;
}

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdConfigSlotsState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    HdConfigSlotsState(ConfigSlotsMode mode, proto::BindGeneration conf_gen);
    HdConfigSlotsState(const HdConfigSlotsState&) = delete;
    HdConfigSlotsState& operator=(const HdConfigSlotsState&) = delete;

    class SlotRow final : public IStateRow<HdConfigSlotsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit SlotRow(cores::ConfigSlot slot);
        app::hd::PageDescription::Row describe(
            const HdConfigSlotsState&,
            const RowView& cx
        ) const override;
        Transition select(HdConfigSlotsState&, const RowCx& cx) override;

    private:
        cores::ConfigSlot slot_;
        std::string label_;
    };

    [[nodiscard]] bool selectable_(cores::ConfigSlot slot, const PageView& at) const noexcept;
    Transition pick_(cores::ConfigSlot slot, PageCall& at);
    const ConfigSlotsMode mode_;
    proto::BindGeneration conf_gen_;
    infra::Tally refusals_{};
};

class HdConfigSlotsPlan final : public HdRowPlan<HdConfigSlotsState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdConfigSlotsPlan(const HdPlanInputs& in, ConfigSlotsMode mode);
    HdConfigSlotsPlan(const HdConfigSlotsPlan&) = delete;
    HdConfigSlotsPlan& operator=(const HdConfigSlotsPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    infra::Tally refusals() const noexcept override;
};

}
