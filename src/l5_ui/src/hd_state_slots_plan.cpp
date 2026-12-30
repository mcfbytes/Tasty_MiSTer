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

HdStateSlotsState::HdStateSlotsState(ConfigSlotsMode mode, proto::BindGeneration conf_gen)
    : mode_(mode),
      conf_gen_(conf_gen) {
    TASTY_SEAT_BODY(HdStateSlotsState);
}

HdStateSlotsPlan::HdStateSlotsPlan(const HdPlanInputs& in, ConfigSlotsMode mode)
    : HdRowPlan<HdStateSlotsState>(mode, in.env.conf_gen) {
    TASTY_SEAT_BODY(HdStateSlotsPlan);
    const bool save = mode == ConfigSlotsMode::Save;
    const std::optional<proto::BitField>& trigger = save ? in.at.menu.verbs.save
                                                         : in.at.menu.verbs.restore;
    const bool gates = in.facts.savestate_declared
        && in.facts.savestate_live
        && trigger
        && in.at.menu.verbs.slot
        && in.at.ctx.ui_requests;
    if (!gates)
        return;
    HdPage0Walk walk;
    if (!walk.run(in.at.menu.items, in.env, !in.front_end, in.facts, in.at))
        return;
    const infra::OptRef<const OptionItem> slots = walk.option_on(*in.at.menu.verbs.slot);
    if (!slots || slots->values.empty())
        return;
    state_.edge_ = walk.trigger_edge(
        trigger,
        save ? Placement::SaveState : Placement::LoadState,
        in.at
    );
    state_.slot_field_ = in.at.menu.verbs.slot;
    state_.current_ = in.at.menu.status.field(*state_.slot_field_);
    const proto::FieldCount count = proto::FieldCount::saturating(slots->values.size());
    proto::FieldValue value{};
    for (const std::string& label : slots->values) {
        std::string text{kSlotWord};
        text.append(hd_label(label));
        list_.add(std::make_unique<HdStateSlotsState::SlotRow>(value, std::move(text)));
        value = value.cycled_forward(count);
    }
}

PageId HdStateSlotsPlan::id() const {
    TASTY_SEAT_BODY(HdStateSlotsPlan);
    return PageId::HdStateSlots;
}

std::string_view HdStateSlotsPlan::title() const {
    TASTY_SEAT_BODY(HdStateSlotsPlan);
    return state_.mode_ == ConfigSlotsMode::Save ? "Save state" : "Load state";
}

infra::Tally HdStateSlotsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdStateSlotsPlan);
    return state_.refusals_;
}

Transition HdStateSlotsState::pick_(proto::FieldValue value, PageCall& at) {
    if (!slot_field_ || !edge_) {
        refusals_.add();
        return Transition::close_all();
    }
    const app::UiRequest::ResetCore pulse{
        .edge = *edge_,
        .scope = app::CoreScope{conf_gen_},
        .select = proto::LinkOp::WriteStatus{.field = *slot_field_, .value = value}
    };
    if (!push_ask(at.ctx.ui_requests, pulse)) {
        refusals_.add();
    } else {
        current_ = value;
    }
    return Transition::close_all();
}

app::hd::PageDescription::Row HdStateSlotsState::SlotRow::describe(
    const HdStateSlotsState& s,
    const RowView&
) const {
    TASTY_SEAT_BODY(SlotRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Action;
    (void)r.label.assign(label_);
    if (value_ == s.current_)
        (void)r.value.assign(kCurrent);
    return r;
}

Transition HdStateSlotsState::SlotRow::select(HdStateSlotsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(SlotRow);
    return s.pick_(value_, cx.at);
}

}
