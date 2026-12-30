// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/hd_settings_profile_plan.h"

#include <array>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "app/ui_request.h"
#include "svc/config/setting_traits.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/settings/setting_words.h"

namespace mister::ui {
namespace {

constexpr std::string_view kTitle = "Settings profile";
constexpr std::string_view kMainName = "MiSTer.ini";
constexpr std::string_view kActive = "Active";
constexpr std::string_view kSwitchHelp = "Select to use this file. The core reloads.";
constexpr std::string_view kActiveHelp = "The file in use now.";
constexpr std::string_view kMore = "More profiles";
constexpr std::string_view kMoreHelp = "Shows the other profiles.";
constexpr std::string_view kFirstPage = "1 of 2";
constexpr std::string_view kSecondPage = "2 of 2";
constexpr std::string_view kQuestionTail = "?";
constexpr std::string_view kQuestionHead = "Use ";
constexpr std::string_view kReloads = "This reloads the core.";
constexpr std::string_view kRestartHead = "These still need a restart:";
constexpr std::string_view kNameJoin = ", ";
constexpr std::array<std::string_view, 2> kYesNo{"Yes", "No"};
constexpr RowIndex kYes{0};
constexpr RowIndex kOnNo{1};

}

HdSettingsProfilePlan::HdSettingsProfilePlan(const HdPlanInputs& in) {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    state_.read_catalog_(in.at);
    lay_();
    if (!state_.offers_(state_.catalog_.active))
        return;
    const RowKey in_use = RowKey::in_space(
        RowKeySpace::Slot,
        RowKey::Ordinal::of_enum(state_.catalog_.active)
    );
    for (const RowIndex i : ui::rows(row_count())) {
        if (row_key(i) == in_use)
            return;
    }
    state_.second_ = true;
    lay_();
}

void HdSettingsProfileState::read_catalog_(PageCall& at) {
    TASTY_SEAT_BODY(HdSettingsProfileState);
    const app::IniCell::Sample held = at.ctx.ini.sample();
    if (held)
        catalog_ = held.value;
}

void HdSettingsProfilePlan::lay_() {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    using ProfileRow = HdSettingsProfileState::ProfileRow;
    std::array<svc::IniChoice, svc::kMaxAltInis + 1> offered{};
    std::size_t count = 0;
    for (std::size_t n = 0; n <= svc::kMaxAltInis; ++n) {
        const svc::IniChoice choice = svc::ini_choice_at(n);
        if (state_.offers_(choice))
            offered[count++] = choice;
    }
    list_.clear();
    RowIndex first{};
    RowCount listed = RowCount::truncating(count);
    if (listed > menu_mask_rows()) {
        if (state_.second_)
            first = row_after(kPerPage);
        listed = state_.second_ ? listed - kPerPage : kPerPage;
        list_.add(std::make_unique<HdSettingsProfileState::MoreRow>()).help = kMoreHelp;
    }
    for (const RowIndex r : rows(first, listed))
        list_.add(std::make_unique<ProfileRow>(RowSpan<const svc::IniChoice>{offered}[r]));
}

void HdSettingsProfilePlan::after_row(PageCall& at) {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    if (!std::exchange(state_.relist_, false))
        return;
    state_.read_catalog_(at);
    lay_();
}

bool HdSettingsProfileState::offers_(svc::IniChoice choice) const noexcept {
    TASTY_SEAT_BODY(HdSettingsProfileState);
    return choice == svc::IniChoice::Main || catalog_.has(choice);
}

std::string_view HdSettingsProfileState::name_of_(svc::IniChoice choice) const noexcept {
    TASTY_SEAT_BODY(HdSettingsProfileState);
    const std::string_view name = catalog_.index.name_for(choice);
    return name.empty() ? kMainName : name;
}

PageId HdSettingsProfilePlan::id() const {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    return PageId::HdSettingsProfile;
}

std::string_view HdSettingsProfilePlan::title() const {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    return kTitle;
}

Footnote HdSettingsProfilePlan::row_footnote(RowIndex i, const PageView&) const {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    Footnote note{};
    const std::optional<RowKey> key = row_key(i);
    if (!key) {
        (void)note.help.assign(list_.help(i));
        return note;
    }
    const RowKey active_key = RowKey::in_space(
        RowKeySpace::Slot,
        RowKey::Ordinal::of_enum(state_.catalog_.active)
    );
    (void)note.help.assign(*key == active_key ? kActiveHelp : kSwitchHelp);
    return note;
}

std::optional<RowKey> HdSettingsProfilePlan::preferred_focus(const PageView&) const noexcept {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_enum(state_.catalog_.active));
}

void HdSettingsProfilePlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    state_.read_catalog_(at);
    lay_();
}

infra::Tally HdSettingsProfilePlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    return state_.refusals_;
}

Transition HdSettingsProfileState::ask_(svc::IniChoice choice, PageCall& at) {
    TASTY_SEAT_BODY(HdSettingsProfileState);
    if (!at.ctx.launches.confirm) {
        refusals_.add();
        return Transition{};
    }
    ConfirmBody body{};
    (void)body.open_line(kQuestionHead);
    (void)body.extend({.text = name_of_(choice)});
    (void)body.extend({.text = kQuestionTail});
    (void)body.open_line(kReloads);
    bool headed = false;
    for (const SettingWords& w : kSettingWords) {
        if (!svc::is_wired(w.id) || svc::traits_of(w.id).apply != svc::ApplyClass::Reboot)
            continue;
        if (!headed) {
            headed = true;
            (void)body.open_line(kRestartHead);
        } else if (body.extend({.text = w.label, .join = kNameJoin})) {
            continue;
        }
        if (!body.open_line(w.label))
            break;
    }
    asked_ = choice;
    ConfirmPage::Spec ask{};
    ask.title = kTitle;
    ask.body = body;
    ask.choices = kYesNo;
    ticket_ = at.ctx.launches.confirm->mint();
    ask.ask = ticket_;
    ask.initial = kOnNo;
    return at.ctx.launches.confirm->open(PageId::Confirm, ask);
}

std::optional<Transition> HdSettingsProfilePlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    const auto confirmed = answer.answering<ConfirmAnswer>(state_.ticket_);
    if (!confirmed)
        return std::nullopt;
    return deliver(*confirmed, *this, at);
}

Transition HdSettingsProfilePlan::on_confirm(RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    if (choice == kYes
        && state_.asked_
        && !push_ask(at.ctx.ui_requests, app::UiRequest::SwitchIni{.ini = *state_.asked_}))
        state_.refusals_.add();
    state_.asked_.reset();
    return Transition::pop();
}

std::optional<RowKey> HdSettingsProfileState::ProfileRow::key() const {
    TASTY_SEAT_BODY(ProfileRow);
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_enum(choice_));
}

bool HdSettingsProfileState::ProfileRow::shown(
    const HdSettingsProfileState& s,
    const RowView&
) const {
    TASTY_SEAT_BODY(ProfileRow);
    return s.offers_(choice_);
}

app::hd::PageDescription::Row HdSettingsProfileState::ProfileRow::describe(
    const HdSettingsProfileState& s,
    const RowView&
) const {
    TASTY_SEAT_BODY(ProfileRow);
    app::hd::PageDescription::Row row{};
    row.kind = app::hd::PageDescription::RowKind::Value;
    (void)row.label.assign(s.name_of_(choice_));
    if (s.catalog_.active == choice_)
        (void)row.value.assign(kActive);
    return row;
}

Transition HdSettingsProfileState::ProfileRow::select(HdSettingsProfileState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ProfileRow);
    if (!s.offers_(choice_) || s.catalog_.active == choice_)
        return Transition{};
    return s.ask_(choice_, cx.at);
}

app::hd::PageDescription::Row HdSettingsProfileState::MoreRow::describe(
    const HdSettingsProfileState& s,
    const RowView&
) const {
    TASTY_SEAT_BODY(MoreRow);
    app::hd::PageDescription::Row row = app::hd::PageDescription::Row::of(
        app::hd::PageDescription::RowKind::Action,
        kMore
    );
    (void)row.value.assign(s.second_ ? kSecondPage : kFirstPage);
    return row;
}

Transition HdSettingsProfileState::MoreRow::select(HdSettingsProfileState& s, const RowCx&) {
    TASTY_SEAT_BODY(MoreRow);
    s.second_ = !s.second_;
    s.relist_ = true;
    return Transition{};
}

}
