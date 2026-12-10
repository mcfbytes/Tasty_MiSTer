// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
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
#include "ui/hd_plan.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdStateSlotsPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdStateSlotsPlan(const HdPlanInputs& in, ConfigSlotsMode mode);
    HdStateSlotsPlan(const HdStateSlotsPlan&) = delete;
    HdStateSlotsPlan& operator=(const HdStateSlotsPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    infra::Tally refusals() const noexcept override;
    [[nodiscard]] infra::Tally commands_published() const noexcept;

private:
    class SlotRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        SlotRow(HdStateSlotsPlan& plan, proto::FieldValue value, std::string label)
            : plan_(plan),
              value_(value),
              label_(std::move(label)) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdStateSlotsPlan& plan_;
        proto::FieldValue value_;
        std::string label_;
    };

    Transition pick_(proto::FieldValue value);

    PageContext& ctx_;
    const ConfigSlotsMode mode_;
    const proto::BindGeneration conf_gen_;
    std::optional<proto::BitField> slot_field_{};
    std::optional<proto::ResetEdge> edge_{};
    proto::FieldValue current_{};
    std::vector<SlotRow> rows_;
    std::vector<std::reference_wrapper<IRow>> refs_;
    infra::Tally refusals_{};
    infra::Tally published_{};
};

}
