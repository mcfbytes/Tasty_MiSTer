// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/bit_field.h"
#include "proto/reset_edge.h"
#include "proto/types.h"
#include "ui/config_slots_mode.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdStateSlotsState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    HdStateSlotsState(ConfigSlotsMode mode, proto::BindGeneration conf_gen);
    HdStateSlotsState(const HdStateSlotsState&) = delete;
    HdStateSlotsState& operator=(const HdStateSlotsState&) = delete;

    class SlotRow final : public IStateRow<HdStateSlotsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        SlotRow(proto::FieldValue value, std::string label)
            : value_(value),
              label_(std::move(label)) {}

        app::hd::PageDescription::Row describe(
            const HdStateSlotsState&,
            const RowView& cx
        ) const override;
        Transition select(HdStateSlotsState&, const RowCx& cx) override;

    private:
        proto::FieldValue value_;
        std::string label_;
    };

    Transition pick_(proto::FieldValue value, PageCall& at);
    const ConfigSlotsMode mode_;
    const proto::BindGeneration conf_gen_;
    std::optional<proto::BitField> slot_field_{};
    std::optional<proto::ResetEdge> edge_{};
    proto::FieldValue current_{};
    infra::Tally refusals_{};
};

class HdStateSlotsPlan final : public HdRowPlan<HdStateSlotsState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdStateSlotsPlan(const HdPlanInputs& in, ConfigSlotsMode mode);
    HdStateSlotsPlan(const HdStateSlotsPlan&) = delete;
    HdStateSlotsPlan& operator=(const HdStateSlotsPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    infra::Tally refusals() const noexcept override;
};

}
