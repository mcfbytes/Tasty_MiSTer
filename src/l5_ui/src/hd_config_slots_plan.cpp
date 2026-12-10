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

infra::OptRef<const app::ConfigSlotTable> slot_table_of(const HdPlanInputs& in) noexcept {
    if (!in.mirror)
        return {};
    return infra::OptRef<const app::ConfigSlotTable>{in.mirror->config_slot_table()};
}

}

HdConfigSlotsPlan::SlotRow::SlotRow(HdConfigSlotsPlan& plan, cores::ConfigSlot slot)
    : plan_(plan),
      slot_(slot),
      label_("Slot ") {
    label_.push_back(slot.digit());
}

HdConfigSlotsPlan::HdConfigSlotsPlan(const HdPlanInputs& in, ConfigSlotsMode mode)
    : ctx_(in.ctx),
      table_(slot_table_of(in)),
      mode_(mode),
      conf_gen_(in.mirror ? in.mirror->conf_gen() : proto::BindGeneration{}) {
    TASTY_SEAT_BODY(HdConfigSlotsPlan);
    if (!table_)
        return;
    for (const RowIndex i : ui::rows(RowCount::of(table_->count)))
        slots_.emplace_back(*this, config_slot_of(i));

    for (SlotRow& s : slots_) {
        if (refs_.empty()) {
            refs_.emplace_back(startup_header_);
        } else if (&s == &slots_[1]) {
            refs_.emplace_back(other_header_);
        }
        refs_.emplace_back(s);
    }
}

PageId HdConfigSlotsPlan::id() const {
    TASTY_SEAT_BODY(HdConfigSlotsPlan);
    return PageId::HdConfigSlots;
}

std::string_view HdConfigSlotsPlan::title() const {
    TASTY_SEAT_BODY(HdConfigSlotsPlan);
    return mode_ == ConfigSlotsMode::Load ? "Load configuration" : "Save configuration";
}

std::span<const std::reference_wrapper<IRow>> HdConfigSlotsPlan::rows() const {
    TASTY_SEAT_BODY(HdConfigSlotsPlan);
    return refs_;
}

infra::Tally HdConfigSlotsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdConfigSlotsPlan);
    return refusals_;
}

infra::Tally HdConfigSlotsPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdConfigSlotsPlan);
    return published_;
}

bool HdConfigSlotsPlan::selectable_(cores::ConfigSlot slot) const noexcept {
    if (mode_ == ConfigSlotsMode::Save || slot == cores::kStartupSlot)
        return true;
    return table_ && table_->exists.contains(slot);
}

Transition HdConfigSlotsPlan::pick_(cores::ConfigSlot slot) {
    if (!selectable_(slot)) {
        refusals_.add();
        return Transition{};
    }
    const app::CoreScope scope{conf_gen_};
    const bool landed = mode_ == ConfigSlotsMode::Load
        ? push_ask(ctx_.ui_requests, app::UiRequest::LoadCoreConfig{.slot = slot, .scope = scope})
        : push_ask(ctx_.ui_requests, app::UiRequest::SaveCoreConfig{.slot = slot, .scope = scope});
    if (!landed) {
        refusals_.add();
        return Transition{};
    }
    published_.add();
    return Transition::pop();
}

Row HdConfigSlotsPlan::SlotRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(SlotRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign(label_);
    const std::string_view preview = plan_.table_->preview[slot_].view();
    (void)r.value.assign(preview.empty() ? kEmptySlot : preview);
    r.enabled = plan_.selectable_(slot_);
    return r;
}

Transition HdConfigSlotsPlan::SlotRow::select(const RowCx&) {
    TASTY_SEAT_BODY(SlotRow);
    return plan_.pick_(slot_);
}

}
