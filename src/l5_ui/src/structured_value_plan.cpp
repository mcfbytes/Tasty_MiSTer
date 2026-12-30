// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/structured_value_plan.h"

#include <algorithm>
#include <string>
#include <utility>

#include "svc/config/setting_read.h"
#include "svc/config/setting_traits.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "ui/row_cx.h"
#include "ui/settings/entry_form.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/modeline_form.h"
#include "ui/settings/pair_form.h"
#include "ui/settings/setting_placement.h"
#include "ui/settings/setting_words.h"
#include "ui/transition.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kRemoveWord = "Remove";
constexpr std::string_view kSaveLabel = "Save";
constexpr std::string_view kAddLabel = "Add entry";
constexpr std::string_view kNoPortWhy = "Settings unavailable.";
constexpr std::string_view kOtherSectionWhy = "Set outside the global section; edit it there.";

std::unique_ptr<IStructuredForm> form_for(svc::SettingId id, std::string_view current) {
    switch (placement_of(id).widget) {
        case SettingWidget::Pair:
            return std::make_unique<PairForm>(current);
        case SettingWidget::Structured:
            return std::make_unique<ModelineForm>(current);
        case SettingWidget::ListEditor:
            return std::make_unique<EntryForm>(
                id == svc::SettingId::Deadzone ? EntryForm::Addable::Yes : EntryForm::Addable::No
            );
        case SettingWidget::NoRow:
        case SettingWidget::Toggle:
        case SettingWidget::Choice:
        case SettingWidget::Stepper:
        case SettingWidget::DecimalStepper:
        case SettingWidget::DevicePick:
        case SettingWidget::SequenceCapture:
        case SettingWidget::FilePick:
        case SettingWidget::CorePick:
        case SettingWidget::TextEntry:
            break;
    }
    return std::make_unique<EntryForm>(EntryForm::Addable::No);
}

}

bool StructuredValueState::FieldRow::shown(const StructuredValueState& s, const RowView&) const {
    TASTY_SEAT_BODY(FieldRow);
    return s.form_->shown(at_);
}

Row StructuredValueState::FieldRow::describe(
    const StructuredValueState& s,
    const RowView& cx
) const {
    TASTY_SEAT_BODY(FieldRow);
    const RowSpan<const StructuredField> fields = std::as_const(*s.form_).fields();
    const StructuredField& f = fields[at_];
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(f.label);
    (void)r.value.assign(f.shown_text());
    r.enabled = s.editable_(cx.at);
    r.steps = r.enabled;
    return r;
}

Transition StructuredValueState::FieldRow::select(StructuredValueState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(FieldRow);
    s.step_field_(at_, CycleDir::Next, cx.at);
    return Transition{};
}

Transition StructuredValueState::FieldRow::step(
    StructuredValueState& s,
    CycleDir dir,
    const RowCx& cx
) {
    TASTY_SEAT_BODY(FieldRow);
    s.step_field_(at_, dir, cx.at);
    return Transition{};
}

bool StructuredValueState::EntryRow::shown(const StructuredValueState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(EntryRow);
    return s.has_entry_(at_, cx.at);
}

Row StructuredValueState::EntryRow::describe(
    const StructuredValueState& s,
    const RowView& cx
) const {
    TASTY_SEAT_BODY(EntryRow);
    Row r{};
    r.kind = RowKind::Value;
    r.enabled = s.editable_(cx.at);
    (void)r.value.assign(kRemoveWord);
    const infra::OptRef<SettingsPort> port = cx.at.ctx.settings;
    if (!port)
        return r;
    const std::optional<svc::SettingValue> entry = svc::setting_entry_in(
        port->config(),
        s.id_,
        at_
    );
    if (entry)
        (void)r.label.assign(entry->as_text().value_or(""));
    return r;
}

Transition StructuredValueState::EntryRow::select(StructuredValueState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(EntryRow);
    return s.remove_entry_(at_, cx.at);
}

Row StructuredValueState::ActionRow::describe(
    const StructuredValueState& s,
    const RowView& cx
) const {
    TASTY_SEAT_BODY(ActionRow);
    const bool adds = s.listing_();
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign(adds ? kAddLabel : kSaveLabel);
    r.enabled = s.editable_(cx.at) && (!adds || s.form_->fields().size() != RowCount{});
    return r;
}

Transition StructuredValueState::ActionRow::select(StructuredValueState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ActionRow);
    return s.listing_() ? s.add_entry_(cx.at) : s.save_(cx.at);
}

StructuredValueState::StructuredValueState(const HdPlanInputs& in, svc::SettingId id) : id_(id) {
    TASTY_SEAT_BODY(StructuredValueState);
    form_ = form_for(id, access_.current(id, in.at.view()).as_text().value_or(""));
}

StructuredValuePlan::StructuredValuePlan(const HdPlanInputs& in, svc::SettingId id)
    : HdRowPlan<StructuredValueState>(in, id) {
    TASTY_SEAT_BODY(StructuredValuePlan);
    for (const RowIndex at : ui::rows(state_.form_->fields().size()))
        list_.add(std::make_unique<StructuredValueState::FieldRow>(at));
    if (state_.listing_()) {
        constexpr std::size_t kEntryRows = 32;
        for (std::size_t i = 0; i < kEntryRows; ++i)
            list_.add(
                std::make_unique<StructuredValueState::EntryRow>(
                    StructuredValueState::EntryIndex::of_row(i).value_or(
                        StructuredValueState::EntryIndex{}
                    )
                )
            );
    }
    list_.add(std::make_unique<StructuredValueState::ActionRow>());
}

PageId StructuredValuePlan::id() const {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return PageId::HdStructuredValue;
}

std::string_view StructuredValuePlan::title() const {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return words_of(state_.id_).label;
}

Footnote StructuredValuePlan::row_footnote(RowIndex, const PageView& at) const {
    TASTY_SEAT_BODY(StructuredValuePlan);
    Footnote note{};
    const ISettingHost::Shown row = state_.access_.shown(state_.id_, at);
    if (!row.enabled) {
        (void)note.help.assign(row.why.view());
    } else if (state_.listing_() && !state_.editable_(at)) {
        (void)note.help.assign(kOtherSectionWhy);
    } else {
        (void)note.help.assign(words_of(state_.id_).help);
    }
    (void)note.key_line.assign(svc::traits_of(state_.id_).ini_key);
    if (!at.ctx.settings)
        (void)note.banner.assign(kNoPortWhy);
    return note;
}

infra::Tally StructuredValuePlan::refusals() const noexcept {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return state_.refusals_.sum(state_.access_.refusals());
}

ISettingHost::Shown StructuredValueState::shown(svc::SettingId id, const PageView& at) const {
    TASTY_SEAT_BODY(StructuredValueState);
    return access_.shown(id, at);
}

void StructuredValueState::step(svc::SettingId id, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(StructuredValueState);
    access_.step(id, dir, at);
}

Transition StructuredValueState::open(svc::SettingId id, PageCall& at) {
    TASTY_SEAT_BODY(StructuredValueState);
    return access_.open(id, at);
}

void StructuredValueState::refuse() {
    TASTY_SEAT_BODY(StructuredValueState);
    refusals_.add();
}

void StructuredValueState::set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) {
    TASTY_SEAT_BODY(StructuredValueState);
    (void)access_.write(id, edit, at);
}

bool StructuredValueState::listing_() const noexcept {
    TASTY_SEAT_BODY(StructuredValueState);
    return placement_of(id_).widget == SettingWidget::ListEditor;
}

bool StructuredValueState::editable_(const PageView& at) const {
    TASTY_SEAT_BODY(StructuredValueState);
    if (!access_.shown(id_, at).enabled)
        return false;
    if (!listing_())
        return true;
    const infra::OptRef<SettingsPort> port = at.ctx.settings;
    return port && port->view().of(id_).source.is_global_or_default();
}

bool StructuredValueState::has_entry_(EntryIndex pos, const PageView& at) const {
    TASTY_SEAT_BODY(StructuredValueState);
    const infra::OptRef<SettingsPort> port = at.ctx.settings;
    if (!port)
        return false;
    return svc::setting_entry_in(port->config(), id_, pos).has_value();
}

void StructuredValueState::step_field_(RowIndex row, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(StructuredValueState);
    if (!editable_(at.view())) {
        refusals_.add();
        return;
    }
    form_->fields()[row].step_by(dir);
}

Transition StructuredValueState::save_(PageCall& at) {
    TASTY_SEAT_BODY(StructuredValueState);
    const std::optional<svc::SettingValue> value = form_->compose();
    if (!value || !editable_(at.view())) {
        refusals_.add();
        return Transition{};
    }
    const svc::SettingEdit edit = svc::SettingEdit::assign(*value);

    if (svc::runs_trial(id_))
        return access_.open_trial(id_, edit, svc::IniScope::global(), at);
    if (!access_.write(id_, edit, at))
        return Transition{};
    return Transition::pop();
}

bool StructuredValueState::list_busy_(PageCall& at) {
    TASTY_SEAT_BODY(StructuredValueState);
    if (!sent_)
        return false;
    const infra::OptRef<SettingsPort> port = at.ctx.settings;
    const std::optional<SettingsPort::Time> now = access_.now(at.view());
    if (!port || !now || port->view().stamp != sent_->stamp || *now >= sent_->until) {
        sent_.reset();
        return false;
    }
    return true;
}

void StructuredValueState::list_sent_(PageCall& at) {
    TASTY_SEAT_BODY(StructuredValueState);
    const infra::OptRef<SettingsPort> port = at.ctx.settings;
    const std::optional<SettingsPort::Time> now = access_.now(at.view());

    constexpr int kWaitWindows = 3;
    if (port && now)
        sent_ = ListSent{port->view().stamp, *now + kWaitWindows * SettingsPort::kQuiet};
}

Transition StructuredValueState::add_entry_(PageCall& at) {
    TASTY_SEAT_BODY(StructuredValueState);
    const std::optional<svc::SettingValue> value = form_->compose();
    if (!value || form_->fields().size() == RowCount{} || !editable_(at.view()) || list_busy_(at)) {
        refusals_.add();
        return Transition{};
    }
    if (access_.write(id_, svc::SettingEdit::add_entry(*value), at))
        list_sent_(at);
    return Transition{};
}

Transition StructuredValueState::remove_entry_(EntryIndex pos, PageCall& at) {
    TASTY_SEAT_BODY(StructuredValueState);
    if (!editable_(at.view()) || list_busy_(at) || !has_entry_(pos, at.view())) {
        refusals_.add();
        return Transition{};
    }
    if (access_.write(id_, svc::SettingEdit::remove_entry(pos), at))
        list_sent_(at);
    return Transition{};
}

std::optional<Transition> StructuredValuePlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return state_.access_.answer(answer, at);
}

}
