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
#include "ui/settings/hd_trial_plan.h"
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

bool StructuredValuePlan::FieldRow::shown() const {
    TASTY_SEAT_BODY(FieldRow);
    return plan_.form_->shown(at_);
}

Row StructuredValuePlan::FieldRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(FieldRow);
    const RowSpan<const StructuredField> fields = std::as_const(*plan_.form_).fields();
    const StructuredField& f = fields[at_];
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(f.label);
    (void)r.value.assign(f.shown_text());
    r.enabled = plan_.editable_();
    r.steps = r.enabled;
    return r;
}

Transition StructuredValuePlan::FieldRow::select(const RowCx&) {
    TASTY_SEAT_BODY(FieldRow);
    plan_.step_field_(at_, CycleDir::Next);
    return Transition{};
}

Transition StructuredValuePlan::FieldRow::step(CycleDir dir, const RowCx&) {
    TASTY_SEAT_BODY(FieldRow);
    plan_.step_field_(at_, dir);
    return Transition{};
}

bool StructuredValuePlan::EntryRow::shown() const {
    TASTY_SEAT_BODY(EntryRow);
    return plan_.has_entry_(at_);
}

Row StructuredValuePlan::EntryRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(EntryRow);
    Row r{};
    r.kind = RowKind::Value;
    r.enabled = plan_.editable_();
    (void)r.value.assign(kRemoveWord);
    const infra::OptRef<SettingsPort> port = plan_.access_.port();
    if (!port)
        return r;
    const std::optional<svc::SettingValue> entry = svc::setting_entry_in(
        port->config().values(),
        plan_.id_,
        at_
    );
    if (entry)
        (void)r.label.assign(entry->as_text().value_or(""));
    return r;
}

Transition StructuredValuePlan::EntryRow::select(const RowCx&) {
    TASTY_SEAT_BODY(EntryRow);
    return plan_.remove_entry_(at_);
}

Row StructuredValuePlan::ActionRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ActionRow);
    const bool adds = plan_.listing_();
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign(adds ? kAddLabel : kSaveLabel);
    r.enabled = plan_.editable_() && (!adds || plan_.form_->fields().size() != RowCount{});
    return r;
}

Transition StructuredValuePlan::ActionRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ActionRow);
    return plan_.listing_() ? plan_.add_entry_() : plan_.save_();
}

StructuredValuePlan::StructuredValuePlan(const HdPlanInputs& in, svc::SettingId id)
    : id_(id),
      access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm) {
    TASTY_SEAT_BODY(StructuredValuePlan);
    form_ = form_for(id, access_.current(id).as_text().value_or(""));
    const auto add = [this](std::unique_ptr<IRow> row) {
        refs_.emplace_back(*row);
        owned_.push_back(std::move(row));
    };
    for (const RowIndex at : ui::rows(form_->fields().size()))
        add(std::make_unique<FieldRow>(*this, at));
    if (listing_()) {

        constexpr std::size_t kEntryRows = 32;
        for (std::size_t i = 0; i < kEntryRows; ++i)
            add(std::make_unique<EntryRow>(*this, EntryIndex::of_row(i).value_or(EntryIndex{})));
    }
    add(std::make_unique<ActionRow>(*this));
}

PageId StructuredValuePlan::id() const {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return PageId::HdStructuredValue;
}

std::string_view StructuredValuePlan::title() const {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return words_of(id_).label;
}

std::span<const std::reference_wrapper<IRow>> StructuredValuePlan::rows() const {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return refs_;
}

RowCx StructuredValuePlan::row_cx() const {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return RowCx{};
}

Footnote StructuredValuePlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(StructuredValuePlan);
    (void)focused;
    Footnote note{};
    const ISettingHost::Shown row = access_.shown(id_);
    if (!row.enabled) {
        (void)note.help.assign(row.why.view());
    } else if (listing_() && !editable_()) {
        (void)note.help.assign(kOtherSectionWhy);
    } else {
        (void)note.help.assign(words_of(id_).help);
    }
    (void)note.key_line.assign(svc::traits_of(id_).ini_key);
    if (!access_.port())
        (void)note.banner.assign(kNoPortWhy);
    return note;
}

infra::Tally StructuredValuePlan::refusals() const noexcept {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return refusals_.sum(access_.refusals());
}

ISettingHost::Shown StructuredValuePlan::shown(svc::SettingId id) const {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return access_.shown(id);
}

void StructuredValuePlan::step(svc::SettingId id, CycleDir dir) {
    TASTY_SEAT_BODY(StructuredValuePlan);
    access_.step(id, dir);
}

Transition StructuredValuePlan::open(svc::SettingId id) {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return access_.open(id);
}

void StructuredValuePlan::refuse() {
    TASTY_SEAT_BODY(StructuredValuePlan);
    refusals_.add();
}

void StructuredValuePlan::set(svc::SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(StructuredValuePlan);
    (void)access_.write(id, edit);
}

bool StructuredValuePlan::listing_() const noexcept {
    TASTY_SEAT_BODY(StructuredValuePlan);
    return placement_of(id_).widget == SettingWidget::ListEditor;
}

bool StructuredValuePlan::editable_() const {
    TASTY_SEAT_BODY(StructuredValuePlan);
    if (!access_.shown(id_).enabled)
        return false;
    if (!listing_())
        return true;
    const infra::OptRef<SettingsPort> port = access_.port();
    return port && port->view().of(id_).source.is_global_or_default();
}

bool StructuredValuePlan::has_entry_(EntryIndex at) const {
    TASTY_SEAT_BODY(StructuredValuePlan);
    const infra::OptRef<SettingsPort> port = access_.port();
    if (!port)
        return false;
    return svc::setting_entry_in(port->config().values(), id_, at).has_value();
}

void StructuredValuePlan::step_field_(RowIndex at, CycleDir dir) {
    TASTY_SEAT_BODY(StructuredValuePlan);
    if (!editable_()) {
        refusals_.add();
        return;
    }
    form_->fields()[at].step_by(dir);
}

Transition StructuredValuePlan::save_() {
    TASTY_SEAT_BODY(StructuredValuePlan);
    const std::optional<svc::SettingValue> value = form_->compose();
    if (!value || !editable_()) {
        refusals_.add();
        return Transition{};
    }
    const svc::SettingEdit edit = svc::SettingEdit::assign(*value);

    if (svc::runs_trial(id_))
        return open_trial(access_, id_, edit);
    if (!access_.write(id_, edit))
        return Transition{};
    return Transition::pop();
}

bool StructuredValuePlan::list_busy_() {
    TASTY_SEAT_BODY(StructuredValuePlan);
    if (!sent_)
        return false;
    const infra::OptRef<SettingsPort> port = access_.port();
    const std::optional<SettingsPort::Time> now = access_.now();
    if (!port || !now || port->view().stamp != sent_->stamp || *now >= sent_->until) {
        sent_.reset();
        return false;
    }
    return true;
}

void StructuredValuePlan::list_sent_() {
    TASTY_SEAT_BODY(StructuredValuePlan);
    const infra::OptRef<SettingsPort> port = access_.port();
    const std::optional<SettingsPort::Time> now = access_.now();

    constexpr int kWaitWindows = 3;
    if (port && now)
        sent_ = ListSent{port->view().stamp, *now + kWaitWindows * SettingsPort::kQuiet};
}

Transition StructuredValuePlan::add_entry_() {
    TASTY_SEAT_BODY(StructuredValuePlan);
    const std::optional<svc::SettingValue> value = form_->compose();
    if (!value || form_->fields().size() == RowCount{} || !editable_() || list_busy_()) {
        refusals_.add();
        return Transition{};
    }
    if (access_.write(id_, svc::SettingEdit::add_entry(*value)))
        list_sent_();
    return Transition{};
}

Transition StructuredValuePlan::remove_entry_(EntryIndex at) {
    TASTY_SEAT_BODY(StructuredValuePlan);
    if (!editable_() || list_busy_() || !has_entry_(at)) {
        refusals_.add();
        return Transition{};
    }
    if (access_.write(id_, svc::SettingEdit::remove_entry(at)))
        list_sent_();
    return Transition{};
}

}
