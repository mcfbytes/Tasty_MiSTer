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

ValueSheetState::ValueSheetState(const HdPlanInputs&, svc::SettingId id)
    : id_(id),
      choices_(RowSpan<const SettingChoice>{setting_choices(id)}) {
    TASTY_SEAT_BODY(ValueSheetState);
}

ValueSheetPlan::ValueSheetPlan(const HdPlanInputs& in, svc::SettingId id)
    : HdRowPlan<ValueSheetState>(in, id) {
    TASTY_SEAT_BODY(ValueSheetPlan);
    const RowIndex first_end = row_after(state_.choices_.size());
    list_.add(
        std::make_unique<ValueSheetState::EndRow>(
            ValueSheetState::EndRow::Kind::Default,
            RowKey::Ordinal::of_row(first_end)
        )
    );
    for (const RowIndex at : ui::rows(state_.choices_.size()))
        list_.add(std::make_unique<ValueSheetState::ChoiceRow>(at));
    list_.add(
        std::make_unique<ValueSheetState::EndRow>(
            ValueSheetState::EndRow::Kind::Reset,
            RowKey::Ordinal::of_row(first_end.next())
        )
    );
}

PageId ValueSheetPlan::id() const {
    TASTY_SEAT_BODY(ValueSheetPlan);
    return PageId::HdValueSheet;
}

std::string_view ValueSheetPlan::title() const {
    TASTY_SEAT_BODY(ValueSheetPlan);
    return words_of(state_.id_).label;
}

Footnote ValueSheetPlan::row_footnote(RowIndex, const PageView& at) const {
    TASTY_SEAT_BODY(ValueSheetPlan);
    Footnote note{};
    if (!state_.access_.present(at))
        (void)note.banner.assign("Settings are unavailable; changes are not saved.");
    (void)note.help.assign(words_of(state_.id_).help);
    (void)note.key_line.assign(svc::traits_of(state_.id_).ini_key);
    return note;
}

std::optional<RowKey> ValueSheetPlan::preferred_focus(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(ValueSheetPlan);
    for (const RowIndex row : ui::rows(state_.choices_.size())) {
        if (state_.in_force_(row, at))
            return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_row(row));
    }
    return std::nullopt;
}

infra::Tally ValueSheetPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(ValueSheetPlan);
    return state_.refusals_.sum(state_.access_.refusals());
}

const SettingChoice& ValueSheetState::choice_(RowIndex at) const {
    TASTY_SEAT_BODY(ValueSheetState);
    return choices_[at];
}

Transition ValueSheetState::apply_(const svc::SettingEdit& edit, PageCall& at) {
    TASTY_SEAT_BODY(ValueSheetState);
    if (svc::runs_trial(id_))
        return access_.open_trial(id_, edit, svc::IniScope::global(), at);
    if (edit.kind() == svc::SettingEdit::Kind::Remove)
        return access_.reset(id_, at);
    const std::optional<svc::SettingValue> value = edit.value();
    if (!value) {
        access_.count_refusal();
        return Transition{};
    }
    return access_.choose(id_, *value, at);
}

bool ValueSheetState::in_force_(RowIndex row, const PageView& at) const {
    TASTY_SEAT_BODY(ValueSheetState);
    return access_.current(id_, at) == setting_choice_value(id_, choices_[row]);
}

std::optional<RowKey> ValueSheetState::ChoiceRow::key() const {
    TASTY_SEAT_BODY(ChoiceRow);
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_row(at_));
}

app::hd::PageDescription::Row ValueSheetState::ChoiceRow::describe(
    const ValueSheetState& s,
    const RowView& cx
) const {
    TASTY_SEAT_BODY(ChoiceRow);
    app::hd::PageDescription::Row row{};
    row.kind = app::hd::PageDescription::RowKind::Value;
    (void)row.label.assign(s.choice_(at_).label);
    if (s.in_force_(at_, cx.at))
        (void)row.value.assign(app::hd::PageDescription::Row::kInForce);
    const svc::SettingValue value = setting_choice_value(s.id_, s.choice_(at_));
    if (setting_value_is_unwired(s.id_, value)) {
        row.enabled = false;
        row.marks = row.marks.with(app::hd::RowMarks::Mark::NotImplemented);
    }
    return row;
}

Transition ValueSheetState::ChoiceRow::select(ValueSheetState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ChoiceRow);
    const svc::SettingValue value = setting_choice_value(s.id_, s.choice_(at_));
    if (setting_value_is_unwired(s.id_, value) || !s.access_.present(cx.at.view())) {
        s.access_.count_refusal();
        return Transition{};
    }
    return s.apply_(svc::SettingEdit::assign(value), cx.at);
}

std::optional<RowKey> ValueSheetState::EndRow::key() const {
    TASTY_SEAT_BODY(EndRow);
    return RowKey::in_space(RowKeySpace::Slot, at_);
}

app::hd::PageDescription::Row ValueSheetState::EndRow::describe(
    const ValueSheetState& s,
    const RowView& cx
) const {
    TASTY_SEAT_BODY(EndRow);
    app::hd::PageDescription::Row row{};
    row.kind = app::hd::PageDescription::RowKind::Value;
    if (kind_ == Kind::Default) {
        (void)row.label.assign(kDefaultLabel);
        (void)row.value.assign(setting_value_label(s.id_, s.access_.built_in(s.id_)).view());
    } else {
        (void)row.label.assign(kResetLabel);
    }
    row.enabled = s.access_.present(cx.at);
    return row;
}

Transition ValueSheetState::EndRow::select(ValueSheetState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(EndRow);
    if (!s.access_.present(cx.at.view())) {
        s.access_.count_refusal();
        return Transition{};
    }
    if (kind_ == Kind::Reset)
        return s.apply_(svc::SettingEdit::remove(), cx.at);
    return s.apply_(svc::SettingEdit::assign(s.access_.built_in(s.id_)), cx.at);
}

std::optional<Transition> ValueSheetPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(ValueSheetPlan);
    return state_.access_.answer(answer, at);
}

}
