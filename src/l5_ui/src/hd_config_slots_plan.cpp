// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_config_slots_plan.h"

#include "app/config_slot_cell.h"
#include "app/ui_request.h"
#include "ui/core_cell_mirror.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kEmptySlot = "(empty)";

}

HdConfigSlotsState::SlotRow::SlotRow(cores::ConfigSlot slot) : slot_(slot), label_("Slot ") {
    label_.push_back(slot.digit());
}

HdConfigSlotsPlan::HdConfigSlotsPlan(const HdPlanInputs& in, ConfigSlotsMode mode)
    : HdRowPlan<HdConfigSlotsState>(
          mode,
          in.mirror ? in.mirror->conf_gen() : proto::BindGeneration{}
      ) {
    TASTY_SEAT_BODY(HdConfigSlotsPlan);
    for (const RowIndex i : ui::rows(RowCount::of(in.at.menu.config_slots.count))) {
        if (i == RowIndex{}) {
            list_.add(std::make_unique<HdHeaderRow>("Startup configuration"));
        } else if (i == RowIndex{1}) {
            list_.add(std::make_unique<HdHeaderRow>("Other configurations"));
        }
        list_.add(std::make_unique<HdConfigSlotsState::SlotRow>(config_slot_of(i)));
    }
}

HdConfigSlotsState::HdConfigSlotsState(ConfigSlotsMode mode, proto::BindGeneration conf_gen)
    : mode_(mode),
      conf_gen_(conf_gen) {
    TASTY_SEAT_BODY(HdConfigSlotsState);
}

PageId HdConfigSlotsPlan::id() const {
    TASTY_SEAT_BODY(HdConfigSlotsPlan);
    return PageId::HdConfigSlots;
}

std::string_view HdConfigSlotsPlan::title() const {
    TASTY_SEAT_BODY(HdConfigSlotsPlan);
    return state_.mode_ == ConfigSlotsMode::Load ? "Load configuration" : "Save configuration";
}

infra::Tally HdConfigSlotsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdConfigSlotsPlan);
    return state_.refusals_;
}

bool HdConfigSlotsState::selectable_(cores::ConfigSlot slot, const PageView& at) const noexcept {
    if (mode_ == ConfigSlotsMode::Save || slot == cores::kStartupSlot)
        return true;
    return at.menu.config_slots.exists.contains(slot);
}

Transition HdConfigSlotsState::pick_(cores::ConfigSlot slot, PageCall& at) {
    if (!selectable_(slot, at.view())) {
        refusals_.add();
        return Transition{};
    }
    const app::CoreScope scope{conf_gen_};
    const bool landed = mode_ == ConfigSlotsMode::Load
        ? push_ask(at.ctx.ui_requests, app::UiRequest::LoadCoreConfig{.slot = slot, .scope = scope})
        : push_ask(
              at.ctx.ui_requests,
              app::UiRequest::SaveCoreConfig{.slot = slot, .scope = scope}
          );
    if (!landed) {
        refusals_.add();
        return Transition{};
    }
    return Transition::pop();
}

Row HdConfigSlotsState::SlotRow::describe(const HdConfigSlotsState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(SlotRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign(label_);
    const std::string_view preview = cx.at.menu.config_slots.preview[slot_].view();
    (void)r.value.assign(preview.empty() ? kEmptySlot : preview);
    r.enabled = s.selectable_(slot_, cx.at);
    return r;
}

Transition HdConfigSlotsState::SlotRow::select(HdConfigSlotsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(SlotRow);
    return s.pick_(slot_, cx.at);
}

}
