// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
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
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_header_row.h"

namespace mister::app {
struct ConfigSlotTable;
}

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdConfigSlotsPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdConfigSlotsPlan(const HdPlanInputs& in, ConfigSlotsMode mode);
    HdConfigSlotsPlan(const HdConfigSlotsPlan&) = delete;
    HdConfigSlotsPlan& operator=(const HdConfigSlotsPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    infra::Tally refusals() const noexcept override;
    [[nodiscard]] infra::Tally commands_published() const noexcept;

private:
    class SlotRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        SlotRow(HdConfigSlotsPlan& plan, cores::ConfigSlot slot);
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdConfigSlotsPlan& plan_;
        cores::ConfigSlot slot_;
        std::string label_;
    };

    [[nodiscard]] bool selectable_(cores::ConfigSlot slot) const noexcept;
    Transition pick_(cores::ConfigSlot slot);

    PageContext& ctx_;
    infra::OptRef<const app::ConfigSlotTable> table_;
    const ConfigSlotsMode mode_;
    proto::BindGeneration conf_gen_;
    infra::Tally refusals_{};
    infra::Tally published_{};
    HdHeaderRow startup_header_{"Startup configuration"};
    HdHeaderRow other_header_{"Other configurations"};
    std::vector<SlotRow> slots_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
