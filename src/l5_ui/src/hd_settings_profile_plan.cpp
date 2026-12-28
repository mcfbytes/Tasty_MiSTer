// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/hd_settings_profile_plan.h"

#include <array>
#include <optional>
#include <span>
#include <string_view>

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
constexpr std::string_view kQuestionTail = "?";
constexpr std::string_view kQuestionHead = "Use ";
constexpr std::string_view kReloads = "This reloads the core.";
constexpr std::string_view kRestartHead = "These still need a restart:";
constexpr std::string_view kNameJoin = ", ";
constexpr std::array<std::string_view, 2> kYesNo{"Yes", "No"};
constexpr RowIndex kYes{0};
constexpr RowIndex kOnNo{1};

}

HdSettingsProfilePlan::HdSettingsProfilePlan(const HdPlanInputs& in) : ctx_(in.ctx) {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    slots_.reserve(svc::kMaxAltInis + 1);
    rows_.reserve(svc::kMaxAltInis + 1);
    for (std::size_t n = 0; n <= svc::kMaxAltInis; ++n)
        slots_.emplace_back(*this, svc::ini_choice_at(n));
    read_catalog_();
}

void HdSettingsProfilePlan::read_catalog_() {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    const app::IniCell::Sample held = ctx_.ini.sample();
    if (held)
        catalog_ = held.value;
    rows_.clear();
    for (std::size_t n = 0; n < slots_.size(); ++n) {
        if (offers_(svc::ini_choice_at(n)))
            rows_.emplace_back(slots_[n]);
    }
}

bool HdSettingsProfilePlan::offers_(svc::IniChoice choice) const noexcept {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    return choice == svc::IniChoice::Main || catalog_.has(choice);
}

std::string_view HdSettingsProfilePlan::name_of_(svc::IniChoice choice) const noexcept {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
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

std::span<const std::reference_wrapper<IRow>> HdSettingsProfilePlan::rows() const {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    return rows_;
}

Footnote HdSettingsProfilePlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    Footnote note{};
    for (const std::reference_wrapper<IRow>& row : rows_) {
        if (&row.get() != &focused)
            continue;
        const std::optional<RowKey> key = focused.key();
        const RowKey active_key = RowKey::in_space(
            RowKeySpace::Slot,
            RowKey::Ordinal::of_enum(catalog_.active)
        );
        const bool active = key && *key == active_key;
        (void)note.help.assign(active ? kActiveHelp : kSwitchHelp);
        break;
    }
    return note;
}

std::optional<RowKey> HdSettingsProfilePlan::preferred_focus() const noexcept {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_enum(catalog_.active));
}

void HdSettingsProfilePlan::refresh(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    read_catalog_();
}

infra::Tally HdSettingsProfilePlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    return refusals_;
}

Transition HdSettingsProfilePlan::ask_(svc::IniChoice choice) {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    if (!ctx_.launches.confirm) {
        refusals_.add();
        return Transition{};
    }
    body_.clear();
    (void)body_.open_line(kQuestionHead);
    (void)body_.extend({.text = name_of_(choice)});
    (void)body_.extend({.text = kQuestionTail});
    (void)body_.open_line(kReloads);
    bool headed = false;
    for (const SettingWords& w : kSettingWords) {
        if (!svc::is_wired(w.id) || svc::traits_of(w.id).apply != svc::ApplyClass::Reboot)
            continue;
        if (!headed) {
            headed = true;
            (void)body_.open_line(kRestartHead);
        } else if (body_.extend({.text = w.label, .join = kNameJoin})) {
            continue;
        }
        if (!body_.open_line(w.label))
            break;
    }
    asked_ = choice;
    ConfirmPage::Spec ask{};
    ask.title = kTitle;
    ask.body = body_.lines();
    ask.choices = kYesNo;
    ask.host = infra::opt_ref_of(static_cast<IConfirmHost*>(this));
    ask.initial = kOnNo;
    return ctx_.launches.confirm->open(PageId::Confirm, ask);
}

Transition HdSettingsProfilePlan::on_confirm(RowIndex choice) {
    TASTY_SEAT_BODY(HdSettingsProfilePlan);
    if (choice == kYes
        && asked_
        && !push_ask(ctx_.ui_requests, app::UiRequest::SwitchIni{.ini = *asked_}))
        refusals_.add();
    asked_.reset();
    return Transition::pop();
}

std::optional<RowKey> HdSettingsProfilePlan::ProfileRow::key() const {
    TASTY_SEAT_BODY(ProfileRow);
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_enum(choice_));
}

bool HdSettingsProfilePlan::ProfileRow::shown() const {
    TASTY_SEAT_BODY(ProfileRow);
    return plan_.offers_(choice_);
}

app::hd::PageDescription::Row HdSettingsProfilePlan::ProfileRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ProfileRow);
    app::hd::PageDescription::Row row{};
    row.kind = app::hd::PageDescription::RowKind::Value;
    (void)row.label.assign(plan_.name_of_(choice_));
    if (plan_.catalog_.active == choice_)
        (void)row.value.assign(kActive);
    return row;
}

Transition HdSettingsProfilePlan::ProfileRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ProfileRow);
    if (!plan_.offers_(choice_) || plan_.catalog_.active == choice_)
        return Transition{};
    return plan_.ask_(choice_);
}

}
