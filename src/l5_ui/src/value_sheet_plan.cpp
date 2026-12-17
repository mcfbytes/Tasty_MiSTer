// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/value_sheet_plan.h"

#include "app/hd/page_description.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_words.h"
#include "ui/settings/settings_port.h"
#include "svc/config/setting_traits.h"

namespace mister::ui {
namespace {

constexpr std::string_view kDefaultLabel = "Default";
constexpr std::string_view kResetLabel = "Reset this setting";

}

ValueSheetPlan::ValueSheetPlan(const HdPlanInputs& in, svc::SettingId id)
    : id_(id),
      access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm),
      choices_(RowSpan<const SettingChoice>{setting_choices(id)}) {
    TASTY_SEAT_BODY(ValueSheetPlan);
    for (const RowIndex at : ui::rows(choices_.size())) {
        owned_.push_back(std::make_unique<ChoiceRow>(*this, at));
        refs_.emplace_back(*owned_.back());
    }

    const RowIndex first_end = row_after(choices_.size());
    owned_.push_back(
        std::make_unique<EndRow>(*this, EndRow::Kind::Default, RowKey::Ordinal::of_row(first_end))
    );
    refs_.emplace(refs_.begin(), *owned_.back());
    owned_.push_back(
        std::make_unique<EndRow>(
            *this,
            EndRow::Kind::Reset,
            RowKey::Ordinal::of_row(first_end.next())
        )
    );
    refs_.emplace_back(*owned_.back());
}

PageId ValueSheetPlan::id() const {
    TASTY_SEAT_BODY(ValueSheetPlan);
    return PageId::HdValueSheet;
}

std::string_view ValueSheetPlan::title() const {
    TASTY_SEAT_BODY(ValueSheetPlan);
    return words_of(id_).label;
}

std::span<const std::reference_wrapper<IRow>> ValueSheetPlan::rows() const {
    TASTY_SEAT_BODY(ValueSheetPlan);
    return refs_;
}

Footnote ValueSheetPlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(ValueSheetPlan);
    Footnote note{};
    if (!access_.present())
        (void)note.banner.assign("Settings are unavailable; changes are not saved.");
    (void)focused;
    (void)note.help.assign(words_of(id_).help);
    (void)note.key_line.assign(svc::traits_of(id_).ini_key);
    return note;
}

std::optional<RowKey> ValueSheetPlan::preferred_focus() const noexcept {
    TASTY_SEAT_BODY(ValueSheetPlan);
    for (const RowIndex at : ui::rows(choices_.size())) {
        if (in_force_(at))
            return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_row(at));
    }
    return std::nullopt;
}

infra::Tally ValueSheetPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(ValueSheetPlan);
    return refusals_.sum(access_.refusals());
}

const SettingChoice& ValueSheetPlan::choice_(RowIndex at) const {
    TASTY_SEAT_BODY(ValueSheetPlan);
    return choices_[at];
}

Transition ValueSheetPlan::apply_(const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(ValueSheetPlan);
    if (svc::runs_trial(id_))
        return open_trial(access_, id_, edit);
    if (edit.kind() == svc::SettingEdit::Kind::Remove)
        return access_.reset(id_);
    const std::optional<svc::SettingValue> value = edit.value();
    if (!value) {
        access_.count_refusal();
        return Transition{};
    }
    return access_.choose(id_, *value);
}

bool ValueSheetPlan::in_force_(RowIndex at) const {
    TASTY_SEAT_BODY(ValueSheetPlan);
    return access_.current(id_) == setting_choice_value(id_, choices_[at]);
}

std::optional<RowKey> ValueSheetPlan::ChoiceRow::key() const {
    TASTY_SEAT_BODY(ChoiceRow);
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_row(at_));
}

app::hd::PageDescription::Row ValueSheetPlan::ChoiceRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ChoiceRow);
    app::hd::PageDescription::Row row{};
    row.kind = app::hd::PageDescription::RowKind::Value;
    (void)row.label.assign(plan_.choice_(at_).label);
    if (plan_.in_force_(at_))
        (void)row.value.assign(app::hd::PageDescription::Row::kInForce);
    const svc::SettingValue value = setting_choice_value(plan_.id_, plan_.choice_(at_));
    if (setting_value_is_unwired(plan_.id_, value)) {
        row.enabled = false;
        row.marks = row.marks.with(app::hd::RowMarks::Mark::NotImplemented);
    }
    return row;
}

Transition ValueSheetPlan::ChoiceRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ChoiceRow);
    const svc::SettingValue value = setting_choice_value(plan_.id_, plan_.choice_(at_));
    if (setting_value_is_unwired(plan_.id_, value) || !plan_.access_.present()) {
        plan_.access_.count_refusal();
        return Transition{};
    }
    return plan_.apply_(svc::SettingEdit::assign(value));
}

std::optional<RowKey> ValueSheetPlan::EndRow::key() const {
    TASTY_SEAT_BODY(EndRow);
    return RowKey::in_space(RowKeySpace::Slot, at_);
}

app::hd::PageDescription::Row ValueSheetPlan::EndRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(EndRow);
    app::hd::PageDescription::Row row{};
    row.kind = app::hd::PageDescription::RowKind::Value;
    if (kind_ == Kind::Default) {
        (void)row.label.assign(kDefaultLabel);
        (void)row.value.assign(
            setting_value_label(plan_.id_, plan_.access_.built_in(plan_.id_)).view()
        );
    } else {
        (void)row.label.assign(kResetLabel);
    }
    row.enabled = plan_.access_.present();
    return row;
}

Transition ValueSheetPlan::EndRow::select(const RowCx&) {
    TASTY_SEAT_BODY(EndRow);
    if (!plan_.access_.present()) {
        plan_.access_.count_refusal();
        return Transition{};
    }
    if (kind_ == Kind::Reset)
        return plan_.apply_(svc::SettingEdit::remove());
    return plan_.apply_(svc::SettingEdit::assign(plan_.access_.built_in(plan_.id_)));
}

}
