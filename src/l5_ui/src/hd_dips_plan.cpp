// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_dips_plan.h"

#include <array>
#include <span>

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
    IHdAction& action,
    infra::OptRef<ConfirmLaunch> confirm
) {
    return HdAskRow::Spec{.label = label, .body = body, .action = action, .confirm = confirm};
}

std::string_view switch_name(std::string_view name) noexcept {
    while (!name.empty() && name.back() == ' ')
        name.remove_suffix(1);
    return name;
}

}

HdDipsPlan::HdDipsPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      table_(
          in.mirror ? infra::OptRef<const app::DipTable>{in.mirror->dip_table()}
                    : infra::OptRef<const app::DipTable>{}
      ),
      conf_gen_(in.mirror ? in.mirror->conf_gen() : proto::BindGeneration{}),
      restore_row_(ask_spec(kRestoreLabel, kRestoreBody, restore_action_, in.ctx.launches.confirm)),
      apply_row_(ask_spec(kApplyLabel, kApplyBody, apply_action_, in.ctx.launches.confirm)),
      save_host_(in.ctx, HdCoreSaveSurface::Target::Dips, kHeading),
      save_row_(save_host_, save_host_.baseline()) {
    TASTY_SEAT_BODY(HdDipsPlan);
    if (table_) {
        for (const RowIndex i : ui::rows(RowCount::of(table_->labels.count)))
            switches_.emplace_back(*this, dip_row_of(i));
    }
    any_ = !switches_.empty();
    for (SwitchRow& s : switches_)
        refs_.emplace_back(s);
    refs_.emplace_back(restore_gate_);
    refs_.emplace_back(apply_gate_);
    refs_.emplace_back(save_gate_);
}

PageId HdDipsPlan::id() const {
    TASTY_SEAT_BODY(HdDipsPlan);
    return PageId::HdDips;
}

std::string_view HdDipsPlan::title() const {
    TASTY_SEAT_BODY(HdDipsPlan);
    return kHeading;
}

std::span<const std::reference_wrapper<IRow>> HdDipsPlan::rows() const {
    TASTY_SEAT_BODY(HdDipsPlan);
    return refs_;
}

RowCount HdDipsPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdDipsPlan);
    return kOneRow;
}

Footnote HdDipsPlan::footnote(const IRow&) const {
    TASTY_SEAT_BODY(HdDipsPlan);
    Footnote f{};
    (void)f.help.assign("Left and Right change a switch. Save settings keeps them.");
    return f;
}

infra::Tally HdDipsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdDipsPlan);
    return refusals_.sum(save_host_.refusals());
}

infra::Tally HdDipsPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdDipsPlan);
    return published_.sum(save_host_.saves());
}

proto::DipChoice HdDipsPlan::stepped_(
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
void HdDipsPlan::push_op_(const A& op) {
    if (!ctx_.link_tx || !ctx_.link_tx->push(op)) {
        refusals_.add();
        return;
    }
    published_.add();
}

void HdDipsPlan::step_(proto::DipRowIndex at, CycleDir dir) {
    const app::DipLabels::Row& row = table_->row(at);
    if (!proto::DipChoice{}.within(row.choices)) {
        refusals_.add();
        return;
    }
    push_op_(
        proto::LinkOp::SetDip{.row = at, .choice = stepped_(table_->current(at), row.choices, dir)}
    );
}

void HdDipsPlan::save_dips_() {
    if (!push_ask(ctx_.ui_requests, app::UiRequest::SaveDips{})) {
        refusals_.add();
        return;
    }
    published_.add();
}

bool HdDipsPlan::SwitchRow::shown() const {
    TASTY_SEAT_BODY(SwitchRow);
    return plan_.table_.has_value();
}

Row HdDipsPlan::SwitchRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(SwitchRow);
    const app::DipLabels::Row& d = plan_.table_->row(at_);
    const proto::DipChoice current = plan_.table_->current(at_);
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

Transition HdDipsPlan::SwitchRow::select(const RowCx&) {
    TASTY_SEAT_BODY(SwitchRow);
    plan_.step_(at_, CycleDir::Next);
    return Transition{};
}

Transition HdDipsPlan::SwitchRow::step(CycleDir dir, const RowCx&) {
    TASTY_SEAT_BODY(SwitchRow);
    plan_.step_(at_, dir);
    return Transition{};
}

Transition HdDipsPlan::RestoreAction::on_yes() {
    TASTY_SEAT_BODY(RestoreAction);
    const app::UiRequest::ResetCoreDefaults ask{.scope = app::CoreScope{plan_.conf_gen_}};
    if (!push_ask(plan_.ctx_.ui_requests, ask)) {
        plan_.refusals_.add();
    } else {
        plan_.published_.add();
    }
    return Transition::pop();
}

Transition HdDipsPlan::ApplyAction::on_yes() {
    TASTY_SEAT_BODY(ApplyAction);
    plan_.save_dips_();
    plan_.push_op_(proto::LinkOp::PulseOption{.bit = proto::kResetBit});
    return Transition::close_all();
}

}
