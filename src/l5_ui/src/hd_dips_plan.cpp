// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_dips_plan.h"

#include <array>
#include <span>

#include "ui/hd_rows/hd_ask_of.h"
#include "app/dip_cell.h"
#include "app/ui_request.h"
#include "ui/confirm_launch.h"
#include "ui/core_cell_mirror.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kRestoreLabel = "Restore defaults";
constexpr std::string_view kApplyLabel = "Reset to apply";
constexpr std::string_view kHeading = "DIP switches";
constexpr std::array<std::string_view, 3> kRestoreBody{
    "Restore every setting of",
    "this core, DIP switches",
    "included, to its defaults?",
};
constexpr std::array<std::string_view, 2> kApplyBody{
    "Save the switches and",
    "reset the core now?",
};

HdAskRow::Spec ask_spec(
    std::string_view label,
    std::span<const std::string_view> body,
    bool offered
) {
    return HdAskRow::Spec{.label = label, .body = body, .offered = offered};
}

std::string_view switch_name(std::string_view name) noexcept {
    while (!name.empty() && name.back() == ' ')
        name.remove_suffix(1);
    return name;
}

}

HdDipsState::HdDipsState(proto::BindGeneration conf_gen)
    : conf_gen_(conf_gen),
      save_host_(HdCoreSaveSurface::Target::Dips, kHeading) {
    TASTY_SEAT_BODY(HdDipsState);
}

HdDipsPlan::HdDipsPlan(const HdPlanInputs& in)
    : HdRowPlan<HdDipsState>(in.mirror ? in.mirror->conf_gen() : proto::BindGeneration{}) {
    TASTY_SEAT_BODY(HdDipsPlan);
    for (const RowIndex i : ui::rows(RowCount::of(in.at.menu.dips.labels.count))) {
        state_.any_ = true;
        list_.add(std::make_unique<HdDipsState::SwitchRow>(dip_row_of(i)));
    }
    const bool offered = in.at.ctx.launches.confirm.has_value();
    list_
        .add(
            std::make_unique<HdAskOf<HdDipsState, HdDipsState::RestoreAction>>(
                ask_spec(kRestoreLabel, kRestoreBody, offered)
            )
        )
        .gate = HdDipsState::Gate::Any;
    list_
        .add(
            std::make_unique<HdAskOf<HdDipsState, HdDipsState::ApplyAction>>(
                ask_spec(kApplyLabel, kApplyBody, offered)
            )
        )
        .gate = HdDipsState::Gate::Any;
    list_.add(std::make_unique<HdSaveRow>()).gate = HdDipsState::Gate::Any;
}

PageId HdDipsPlan::id() const {
    TASTY_SEAT_BODY(HdDipsPlan);
    return PageId::HdDips;
}

std::string_view HdDipsPlan::title() const {
    TASTY_SEAT_BODY(HdDipsPlan);
    return kHeading;
}

RowCount HdDipsPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdDipsPlan);
    return kOneRow;
}

Footnote HdDipsPlan::row_footnote(RowIndex, const PageView&) const {
    TASTY_SEAT_BODY(HdDipsPlan);
    Footnote f{};
    (void)f.help.assign("Left and Right change a switch. Save settings keeps them.");
    return f;
}

infra::Tally HdDipsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdDipsPlan);
    return state_.refusals_.sum(state_.save_host_.refusals());
}

proto::DipChoice HdDipsState::stepped_(
    proto::DipChoice cur,
    proto::DipChoiceCount choices,
    CycleDir dir
) {
    if (!cur.within(choices))
        return proto::DipChoice{};
    if (dir == CycleDir::Next)
        return cur.next(choices);
    proto::DipChoice before = cur;
    choices.each([&](proto::DipChoice c) {
        if (c.next(choices) == cur)
            before = c;
    });
    return before;
}

template <class A>
void HdDipsState::push_op_(const A& op, PageCall& at) {
    if (!at.ctx.link_tx || !at.ctx.link_tx->push(op))
        refusals_.add();
}

void HdDipsState::step_(proto::DipRowIndex index, CycleDir dir, PageCall& at) {
    const app::DipLabels::Row& row = at.menu.dips.row(index);
    if (!proto::DipChoice{}.within(row.choices)) {
        refusals_.add();
        return;
    }
    push_op_(
        proto::LinkOp::SetDip{
            .row = index,
            .choice = stepped_(at.menu.dips.current(index), row.choices, dir)
        },
        at
    );
}

void HdDipsState::save_dips_(PageCall& at) {
    if (!push_ask(at.ctx.ui_requests, app::UiRequest::SaveDips{}))
        refusals_.add();
}

Row HdDipsState::SwitchRow::describe(const HdDipsState&, const RowView& cx) const {
    TASTY_SEAT_BODY(SwitchRow);
    const app::DipLabels::Row& d = cx.at.menu.dips.row(at_);
    const proto::DipChoice current = cx.at.menu.dips.current(at_);
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(switch_name(d.name.view()));
    if (current.within(d.choices))
        (void)r.value.assign(current.pick(d.ids).view());
    const bool any = proto::DipChoice{}.within(d.choices);
    r.steps = any;
    r.enabled = any;
    return r;
}

Transition HdDipsState::SwitchRow::select(HdDipsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(SwitchRow);
    s.step_(at_, CycleDir::Next, cx.at);
    return Transition{};
}

Transition HdDipsState::SwitchRow::step(HdDipsState& s, CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(SwitchRow);
    s.step_(at_, dir, cx.at);
    return Transition{};
}

Transition HdDipsState::RestoreAction::on_yes(HdDipsState& s, PageCall& at) {
    TASTY_SEAT_BODY(RestoreAction);
    const app::UiRequest::ResetCoreDefaults ask{.scope = app::CoreScope{s.conf_gen_}};
    if (!push_ask(at.ctx.ui_requests, ask))
        s.refusals_.add();
    return Transition::pop();
}

Transition HdDipsState::ApplyAction::on_yes(HdDipsState& s, PageCall& at) {
    TASTY_SEAT_BODY(ApplyAction);
    s.save_dips_(at);
    s.push_op_(proto::LinkOp::PulseOption{.bit = proto::kResetBit}, at);
    return Transition::close_all();
}

}
