// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_state_slots_plan.h"

#include <utility>

#include "app/ui_request.h"
#include "infra/tally.h"
#include "proto/link_op.h"
#include "ui/core_verbs.h"
#include "ui/hd_label.h"
#include "ui/hd_page0_walk.h"
#include "ui/hd_plan_inputs.h"
#include "ui/option_item.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/placement.h"
#include "ui/status_view.h"

namespace mister::ui {
namespace {

constexpr std::string_view kSlotWord = "Slot ";
constexpr std::string_view kCurrent = "Current";

}

HdStateSlotsPlan::HdStateSlotsPlan(const HdPlanInputs& in, ConfigSlotsMode mode)
    : ctx_(in.ctx),
      mode_(mode),
      conf_gen_(in.env.conf_gen) {
    TASTY_SEAT_BODY(HdStateSlotsPlan);
    const bool save = mode_ == ConfigSlotsMode::Save;
    const std::optional<proto::BitField>& trigger = save ? in.verbs.save : in.verbs.restore;
    const bool gates = in.facts.savestate_declared
        && in.facts.savestate_live
        && trigger
        && in.verbs.slot
        && ctx_.ui_requests;
    if (!gates)
        return;
    HdPage0Walk walk;
    if (!walk.run(in.items, in.env, !in.front_end, in.verbs, in.facts))
        return;
    const infra::OptRef<const OptionItem> slots = walk.option_on(*in.verbs.slot);
    if (!slots || slots->values.empty())
        return;
    edge_ = walk.trigger_edge(trigger, save ? Placement::SaveState : Placement::LoadState);
    slot_field_ = in.verbs.slot;
    current_ = in.status.field(*slot_field_);
    const proto::FieldCount count = proto::FieldCount::saturating(slots->values.size());
    rows_.reserve(slots->values.size());
    proto::FieldValue value{};
    for (const std::string& label : slots->values) {
        std::string text{kSlotWord};
        text.append(hd_label(label));
        rows_.emplace_back(*this, value, std::move(text));
        value = value.cycled_forward(count);
    }
    refs_.reserve(rows_.size());
    for (SlotRow& r : rows_)
        refs_.emplace_back(r);
}

PageId HdStateSlotsPlan::id() const {
    TASTY_SEAT_BODY(HdStateSlotsPlan);
    return PageId::HdStateSlots;
}

std::string_view HdStateSlotsPlan::title() const {
    TASTY_SEAT_BODY(HdStateSlotsPlan);
    return mode_ == ConfigSlotsMode::Save ? "Save state" : "Load state";
}

std::span<const std::reference_wrapper<IRow>> HdStateSlotsPlan::rows() const {
    TASTY_SEAT_BODY(HdStateSlotsPlan);
    return refs_;
}

infra::Tally HdStateSlotsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdStateSlotsPlan);
    return refusals_;
}

infra::Tally HdStateSlotsPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdStateSlotsPlan);
    return published_;
}

Transition HdStateSlotsPlan::pick_(proto::FieldValue value) {
    if (!slot_field_ || !edge_) {
        refusals_.add();
        return Transition::close_all();
    }
    const app::UiRequest::ResetCore pulse{
        .edge = *edge_,
        .scope = app::CoreScope{conf_gen_},
        .select = proto::LinkOp::WriteStatus{.field = *slot_field_, .value = value}
    };
    if (!push_ask(ctx_.ui_requests, pulse)) {
        refusals_.add();
    } else {
        published_.add();
        current_ = value;
    }
    return Transition::close_all();
}

app::hd::PageDescription::Row HdStateSlotsPlan::SlotRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(SlotRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Action;
    (void)r.label.assign(label_);
    if (value_ == plan_.current_)
        (void)r.value.assign(kCurrent);
    return r;
}

Transition HdStateSlotsPlan::SlotRow::select(const RowCx&) {
    TASTY_SEAT_BODY(SlotRow);
    return plan_.pick_(value_);
}

}
