// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/setting_format.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>

#include "infra/decimal_text.h"
#include "infra/hex_text.h"
#include "os/clock.h"
#include "svc/config/setting_read.h"
#include "svc/config/ini_edit.h"
#include "svc/config/setting_source.h"
#include "svc/config/setting_traits.h"
#include "svc/config/unwired_value.h"
#include "ui/confirm_launch.h"
#include "ui/page_arg.h"
#include "ui/row.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/setting_placement.h"
#include "ui/settings/setting_row.h"
#include "ui/settings/setting_words.h"
#include "ui/settings/settings_port.h"
#include "ui/settings/trial_session.h"

namespace mister::ui {
namespace {

using svc::SettingId;
using svc::SettingNumber;
using svc::SettingValue;

constexpr SettingNumber kOff{0};
constexpr SettingNumber kOn{1};

constexpr std::size_t kInlineChoices = 4;
constexpr SettingNumber kNoEntriesCount{0};
constexpr SettingNumber kOneEntryCount{1};
constexpr std::string_view kHexPrefix = "0x";
constexpr std::string_view kOffWord = "Off";
constexpr std::string_view kOnWord = "On";
constexpr std::string_view kNotSetWord = "Not set";
constexpr std::string_view kNoEntries = "None";
constexpr std::string_view kOneEntry = "1 entry";
constexpr std::string_view kEntriesWord = " entries";
constexpr std::string_view kDefaultSection = "default";
constexpr std::string_view kGlobalSection = "MiSTer";
constexpr std::string_view kKeyLineJoin = " - ";
constexpr std::string_view kUnavailableWhy = "Settings unavailable.";
constexpr std::string_view
    kUnwiredWhy = "Not implemented in this firmware yet. The value in MiSTer.ini is kept.";
constexpr std::string_view kBlockedWhy = "Blocked by ";
constexpr std::string_view kNoEditorWhy = "No editor in this menu yet. Change it in MiSTer.ini.";
constexpr std::array<std::string_view, 2> kStartBody{
    "This changes how MiSTer starts.",
    "Apply it?"
};
constexpr std::array<std::string_view, 2> kYesNo{"Yes", "No"};
constexpr RowIndex kNoChoice{1};
constexpr std::string_view kUnavailableBanner = "Settings are unavailable; changes are not saved.";
constexpr std::string_view kReloadBanner = "Saved. Reload the core to apply.";
constexpr std::string_view kRebootBanner = "Saved. Reboot to apply.";
constexpr std::string_view kUntriedHelp = "Select tries this picture. Nothing is saved until Keep.";

bool matches(SettingId id, const SettingChoice& row, const SettingValue& value) noexcept {
    if (svc::setting_form_of(id) == svc::SettingForm::Text)
        return value.as_text() == std::optional{row.text};
    return value.as_number() == std::optional{row.number};
}

SettingValueLabel number_label(SettingId id, SettingNumber n) noexcept {
    SettingValueLabel out{};
    const svc::SettingTraits& traits = svc::traits_of(id);
    if (traits.ladder.off && *traits.ladder.off == n) {
        (void)out.assign(kOffWord);
        return out;
    }
    switch (traits.shape) {
        case svc::ValueShape::Hex:
            (void)out.assign(kHexPrefix);
            (void)out.append(infra::HexText{n.hex_bits()}.c_str());
            return out;
        case svc::ValueShape::Decimal: {
            const SettingNumber whole{n.whole_units()};
            if (n.negative() && whole == SettingNumber{})
                (void)out.assign("-");
            (void)out.append(whole.decimal_text().view());
            (void)out.append(".");
            (void)out.append(infra::DecimalText{n.tenth_digit()}.view());
            return out;
        }
        case svc::ValueShape::Integer:
        case svc::ValueShape::Text:
        case svc::ValueShape::List:
            break;
    }
    (void)out.assign(n.decimal_text().view());
    return out;
}

bool has_editor(SettingId id) noexcept {
    switch (placement_of(id).widget) {
        case SettingWidget::Toggle:
        case SettingWidget::Choice:
        case SettingWidget::Stepper:
        case SettingWidget::DecimalStepper:
        case SettingWidget::Pair:
        case SettingWidget::ListEditor:
            return true;
        case SettingWidget::Structured:
            return setting_has_structured_editor(id);
        case SettingWidget::NoRow:
        case SettingWidget::DevicePick:
        case SettingWidget::SequenceCapture:
        case SettingWidget::FilePick:
        case SettingWidget::CorePick:
        case SettingWidget::TextEntry:
            return false;
    }
    return false;
}

bool verdict_failed(svc::SettingVerdict v) noexcept {
    switch (v) {
        case svc::SettingVerdict::Written:
        case svc::SettingVerdict::WrittenShadowed:
        case svc::SettingVerdict::Unchanged:
        case svc::SettingVerdict::kCount:
            return false;
        case svc::SettingVerdict::RefusedStale:
        case svc::SettingVerdict::RefusedVerify:
        case svc::SettingVerdict::RefusedRange:
        case svc::SettingVerdict::RefusedUnwired:
        case svc::SettingVerdict::RefusedScope:
        case svc::SettingVerdict::WriteFailed:
            return true;
    }
    return false;
}

bool is_this_core_source(svc::SettingSource::Kind kind) noexcept {
    switch (kind) {
        case svc::SettingSource::Kind::ExactCore:
        case svc::SettingSource::Kind::PrefixWildcard:
        case svc::SettingSource::Kind::LoadKind:
        case svc::SettingSource::Kind::VideoSection:
            return true;
        case svc::SettingSource::Kind::Default:
        case svc::SettingSource::Kind::Global:
        case svc::SettingSource::Kind::AnyCore:
        case svc::SettingSource::Kind::kCount:
            return false;
    }
    return false;
}

}

std::span<const SettingChoice> setting_choices(SettingId id) {
    std::size_t first = kSettingChoices.size();
    std::size_t count = 0;
    for (std::size_t i = 0; i < kSettingChoices.size(); ++i) {
        if (kSettingChoices[i].id != id)
            continue;
        if (count == 0)
            first = i;
        ++count;
    }
    if (count == 0)
        return {};
    return std::span<const SettingChoice>{kSettingChoices}.subspan(first, count);
}

SettingValue setting_choice_value(SettingId id, const SettingChoice& row) {
    if (svc::setting_form_of(id) == svc::SettingForm::Text)
        return SettingValue::text(row.text).value_or(SettingValue{});
    return SettingValue::number(row.number);
}

SettingValueLabel setting_value_label(SettingId id, const SettingValue& value) {
    SettingValueLabel out{};
    for (const SettingChoice& c : setting_choices(id)) {
        if (matches(id, c, value)) {
            (void)out.assign(c.label);
            return out;
        }
    }
    if (const std::optional<std::string_view> text = value.as_text()) {
        (void)out.assign(text->empty() ? kNotSetWord : *text);
        return out;
    }
    const std::optional<SettingNumber> n = value.as_number();
    if (!n)
        return out;
    if (svc::setting_form_of(id) == svc::SettingForm::List) {
        if (*n == kNoEntriesCount) {
            (void)out.assign(kNoEntries);
        } else if (*n == kOneEntryCount) {
            (void)out.assign(kOneEntry);
        } else {
            (void)out.assign(n->decimal_text().view());
            (void)out.append(kEntriesWord);
        }
        return out;
    }
    if (placement_of(id).widget == SettingWidget::Toggle) {
        (void)out.assign(*n == kOn ? kOnWord : kOffWord);
        return out;
    }
    return number_label(id, *n);
}

std::optional<SettingValue> setting_stepped(SettingId id, const SettingValue& from, CycleDir dir) {
    switch (placement_of(id).widget) {
        case SettingWidget::Toggle: {
            const std::optional<SettingNumber> n = from.as_number();
            if (!n)
                return std::nullopt;
            return SettingValue::number(*n == kOn ? kOff : kOn);
        }
        case SettingWidget::Stepper:
        case SettingWidget::DecimalStepper: {
            const std::optional<SettingNumber> n = from.as_number();
            if (!n)
                return std::nullopt;
            using Ladder = svc::SettingTraits::Ladder;
            const Ladder::Direction heading = dir == CycleDir::Next ? Ladder::Direction::Up
                                                                    : Ladder::Direction::Down;
            const SettingNumber to = svc::traits_of(id)
                                         .ladder.stepped(*n, heading, Ladder::Stride::Fine);
            if (to == *n)
                return std::nullopt;
            return SettingValue::number(to);
        }
        case SettingWidget::Choice: {
            const std::span<const SettingChoice> choices = setting_choices(id);
            const std::size_t count = choices.size();
            if (count == 0)
                return std::nullopt;
            std::optional<std::size_t> at;
            for (std::size_t i = 0; i < count; ++i) {
                if (matches(id, choices[i], from))
                    at = i;
            }
            for (std::size_t hop = 1; hop <= count; ++hop) {
                std::size_t i = 0;
                if (dir == CycleDir::Next) {
                    i = at ? (*at + hop) % count : hop - 1;
                } else {
                    i = at ? (*at + count - hop) % count : count - hop;
                }
                const SettingValue candidate = setting_choice_value(id, choices[i]);
                if (!setting_value_is_unwired(id, candidate))
                    return candidate;
            }
            return std::nullopt;
        }
        case SettingWidget::NoRow:
        case SettingWidget::Pair:
        case SettingWidget::Structured:
        case SettingWidget::ListEditor:
        case SettingWidget::DevicePick:
        case SettingWidget::SequenceCapture:
        case SettingWidget::FilePick:
        case SettingWidget::CorePick:
        case SettingWidget::TextEntry:
            return std::nullopt;
    }
    return std::nullopt;
}

bool setting_value_is_unwired(SettingId id, const SettingValue& value) {
    const std::optional<SettingNumber> n = value.as_number();
    for (const svc::UnwiredValue& u : svc::kUnwiredValues) {
        if (u.id != id)
            continue;
        if (u.form == svc::UnwiredValue::Form::Number) {
            if (n && u.number == *n)
                return true;
        } else if (value == svc::setting_built_in(id)) {
            return true;
        }
    }
    return false;
}

SettingId setting_home_of(SettingId id) noexcept {
    const SettingPlacement& p = placement_of(id);
    if (p.widget == SettingWidget::NoRow)
        return p.successor;
    if (p.shares_row_with != SettingId::kCount)
        return p.shares_row_with;
    return id;
}

bool setting_has_structured_editor(SettingId id) noexcept {
    return id == SettingId::VideoMode
        || id == SettingId::VideoModePal
        || id == SettingId::VideoModeNtsc;
}

std::optional<SettingGroup> setting_group_of(SettingId id) noexcept {
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.kind == SettingLayoutRow::Kind::Key && r.key == id)
            return r.group;
    }
    return std::nullopt;
}

bool SettingAccess::present() const noexcept {
    TASTY_SEAT_BODY(SettingAccess);
    return port_ && clock_;
}

std::optional<os::RawMonotonicClock::time_point> SettingAccess::now() const {
    TASTY_SEAT_BODY(SettingAccess);
    if (!clock_)
        return std::nullopt;
    return clock_->now();
}

SettingValue SettingAccess::current(SettingId id) const {
    TASTY_SEAT_BODY(SettingAccess);
    if (!port_)
        return SettingValue{};
    if (const std::optional<SettingValue> held = untried(id))
        return *held;
    const std::optional<SettingValue> pending = port_->pending_value(id);
    return pending ? *pending : svc::setting_value_in(port_->config(), id);
}

bool SettingAccess::writable_(SettingId id) const {
    TASTY_SEAT_BODY(SettingAccess);
    if (!present() || !svc::is_wired(id))
        return false;
    return port_->view().of(id).rule.kind != svc::SettingRuleState::Kind::BlockedBy;
}

ISettingHost::Shown SettingAccess::shown(SettingId id) const {
    TASTY_SEAT_BODY(SettingAccess);
    using Mark = app::hd::RowMarks::Mark;
    ISettingHost::Shown out{};
    if (!port_) {
        out.enabled = false;
        (void)out.why.assign(kUnavailableWhy);
        return out;
    }
    const std::optional<SettingValue> untried_value = untried(id);
    const std::optional<SettingValue> pending = untried_value ? untried_value
                                                              : port_->pending_value(id);
    const SettingValue held = svc::setting_value_in(port_->config(), id);
    const SettingValue& value = pending ? *pending : held;
    out.value = setting_value_label(id, value);
    out.on = placement_of(id).widget == SettingWidget::Toggle
        && value.as_number() == std::optional{kOn};

    const app::SettingsViewEntry& entry = port_->view().of(id);
    const svc::SettingTraits& traits = svc::traits_of(id);
    if (value != built_in(id))
        out.marks = out.marks.with(Mark::Changed);
    if (is_this_core_source(entry.source.kind))
        out.marks = out.marks.with(Mark::ThisCore);
    if (entry.rule.kind == svc::SettingRuleState::Kind::OverriddenBy)
        out.marks = out.marks.with(Mark::Overridden);

    const svc::ApplyClass waits = pending && !untried_value ? traits.apply : port_->awaiting(id);
    if (waits == svc::ApplyClass::NextCore)
        out.marks = out.marks.with(Mark::NextCore);
    if (waits == svc::ApplyClass::Reboot)
        out.marks = out.marks.with(Mark::Reboot);
    const bool unwired_value = setting_value_is_unwired(id, value);
    const bool wired = svc::is_wired(id);
    if (!wired || unwired_value)
        out.marks = out.marks.with(Mark::NotImplemented);
    if (verdict_failed(port_->last_verdict(id)))
        out.marks = out.marks.with(Mark::NotSaved);

    const bool blocked = entry.rule.kind == svc::SettingRuleState::Kind::BlockedBy;
    if (!present()) {
        out.enabled = false;
        (void)out.why.assign(kUnavailableWhy);
    } else if (!wired) {
        out.enabled = false;
        (void)out.why.assign(kUnwiredWhy);
    } else if (blocked) {
        out.enabled = false;
        (void)out.why.assign(kBlockedWhy);
        if (entry.rule.by != SettingId::kCount)
            (void)out.why.append(words_of(entry.rule.by).label);
    } else if (!has_editor(id)) {
        out.enabled = false;
        (void)out.why.assign(kNoEditorWhy);
    }

    if (out.enabled && traits.risk != svc::Risk::StartTime) {
        switch (placement_of(id).widget) {
            case SettingWidget::Toggle:
            case SettingWidget::Stepper:
            case SettingWidget::DecimalStepper:
                out.steps = true;
                break;
            case SettingWidget::Choice: {
                const std::size_t n = setting_choices(id).size();
                out.steps = n != 0 && n <= kInlineChoices;
                break;
            }
            case SettingWidget::NoRow:
            case SettingWidget::Pair:
            case SettingWidget::Structured:
            case SettingWidget::ListEditor:
            case SettingWidget::DevicePick:
            case SettingWidget::SequenceCapture:
            case SettingWidget::FilePick:
            case SettingWidget::CorePick:
            case SettingWidget::TextEntry:
                break;
        }
    }
    return out;
}

void SettingAccess::step(SettingId id, CycleDir dir) {
    TASTY_SEAT_BODY(SettingAccess);
    if (!writable_(id)) {
        refusals_.add();
        return;
    }
    if (svc::traits_of(id).risk == svc::Risk::StartTime) {
        refusals_.add();
        return;
    }
    const std::optional<SettingValue> next = setting_stepped(id, current(id), dir);
    if (!next)
        return;
    if (svc::runs_trial(id))
        return hold_untried(id, *next);
    (void)write(id, svc::SettingEdit::assign(*next));
}

std::optional<SettingValue> SettingAccess::untried(SettingId id) const {
    TASTY_SEAT_BODY(SettingAccess);
    if (!untried_ || untried_->id != id)
        return std::nullopt;
    return untried_->value;
}

void SettingAccess::hold_untried(SettingId id, const SettingValue& value) {
    TASTY_SEAT_BODY(SettingAccess);

    untried_.reset();
    if (value != current(id))
        untried_ = Untried{.id = id, .value = value};
}

Transition SettingAccess::try_value(SettingId id, const svc::IniScope& scope) {
    TASTY_SEAT_BODY(SettingAccess);
    std::optional<SettingValue> value = untried(id);
    untried_.reset();
    if (!value)
        value = setting_stepped(id, current(id), CycleDir::Next);
    if (!value) {
        refusals_.add();
        return Transition{};
    }
    return open_trial(*this, id, svc::SettingEdit::assign(*value), scope);
}

Transition SettingAccess::open(SettingId id) {
    TASTY_SEAT_BODY(SettingAccess);
    if (!shown(id).enabled) {
        refusals_.add();
        return Transition{};
    }
    const bool tried = svc::runs_trial(id);
    switch (placement_of(id).widget) {
        case SettingWidget::Toggle:
        case SettingWidget::Stepper:
        case SettingWidget::DecimalStepper: {
            if (tried)
                return try_value(id, svc::IniScope::global());
            const std::optional<SettingValue> next = setting_stepped(
                id,
                current(id),
                CycleDir::Next
            );
            return next ? apply_(id, svc::SettingEdit::assign(*next), false) : Transition{};
        }
        case SettingWidget::Choice:
            if (tried && untried(id))
                return try_value(id, svc::IniScope::global());
            return Transition::push(PageId::HdValueSheet, PageArg{id});
        case SettingWidget::Pair:
        case SettingWidget::ListEditor:
            return Transition::push(PageId::HdStructuredValue, PageArg{id});
        case SettingWidget::Structured:
            if (setting_has_structured_editor(id))
                return Transition::push(PageId::HdStructuredValue, PageArg{id});
            break;
        case SettingWidget::NoRow:
        case SettingWidget::DevicePick:
        case SettingWidget::SequenceCapture:
        case SettingWidget::FilePick:
        case SettingWidget::CorePick:
        case SettingWidget::TextEntry:
            break;
    }
    refusals_.add();
    return Transition{};
}

Transition SettingAccess::choose(SettingId id, const SettingValue& value) {
    TASTY_SEAT_BODY(SettingAccess);
    return apply_(id, svc::SettingEdit::assign(value), true);
}

Transition SettingAccess::reset(SettingId id) {
    TASTY_SEAT_BODY(SettingAccess);
    return apply_(id, svc::SettingEdit::remove(), true);
}

SettingValue SettingAccess::built_in(SettingId id) const {
    TASTY_SEAT_BODY(SettingAccess);
    return svc::setting_built_in(id);
}

Transition SettingAccess::apply_(SettingId id, const svc::SettingEdit& edit, bool pop_after) {
    TASTY_SEAT_BODY(SettingAccess);
    if (svc::traits_of(id).risk == svc::Risk::StartTime) {
        if (!writable_(id) || !confirm_) {
            refusals_.add();
            return Transition{};
        }
        asked_ = Asked{id, edit};
        ConfirmPage::Spec ask{};
        ask.title = words_of(id).label;
        ask.body = kStartBody;
        ask.choices = kYesNo;
        ask.host = infra::opt_ref_of(static_cast<IConfirmHost*>(this));
        ask.initial = kNoChoice;
        return confirm_->open(PageId::Confirm, ask);
    }
    if (!write(id, edit))
        return Transition{};
    return pop_after ? Transition::pop() : Transition{};
}

Transition SettingAccess::on_confirm(RowIndex choice) {
    TASTY_SEAT_BODY(SettingAccess);
    if (choice == RowIndex{} && asked_)
        (void)write(asked_->id, asked_->edit);
    asked_.reset();
    return Transition::pop();
}

bool SettingAccess::write(SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(SettingAccess);
    if (!writable_(id)) {
        refusals_.add();
        return false;
    }
    const svc::IniEdit ask{.id = id, .scope = svc::IniScope::global(), .edit = edit};
    if (!port_->set(ask, clock_->now())) {
        refusals_.add();
        return false;
    }
    return true;
}

Footnote SettingAccess::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(SettingAccess);
    Footnote note{};
    if (!port_) {
        (void)note.banner.assign(kUnavailableBanner);
    } else if (port_->awaiting_any() == svc::ApplyClass::Reboot) {
        (void)note.banner.assign(kRebootBanner);
    } else if (port_->awaiting_any() == svc::ApplyClass::NextCore) {
        (void)note.banner.assign(kReloadBanner);
    }
    const std::optional<RowKey> key = focused.key();
    const std::optional<SettingId> id = key ? setting_of_row_key(*key) : std::nullopt;
    if (!id)
        return note;
    const ISettingHost::Shown row = shown(*id);
    (void)note.help.assign(row.enabled || row.why.empty() ? words_of(*id).help : row.why.view());
    if (row.enabled && untried(*id))
        (void)note.help.assign(kUntriedHelp);
    (void)note.key_line.assign(svc::traits_of(*id).ini_key);
    if (!port_)
        return note;
    (void)note.key_line.append(kKeyLineJoin);
    const svc::SettingSource source = port_->view().of(*id).source;
    if (source.kind == svc::SettingSource::Kind::Default) {
        (void)note.key_line.append(kDefaultSection);
        return note;
    }
    std::string_view name = port_->view().section_name(source);
    if (name.empty() && source.kind == svc::SettingSource::Kind::Global)
        name = kGlobalSection;
    const bool bracketed = !name.empty() && name.front() == '[';
    if (!bracketed)
        (void)note.key_line.append("[");
    (void)note.key_line.append(name);
    if (!bracketed)
        (void)note.key_line.append("]");
    return note;
}

Transition open_trial(
    SettingAccess& access,
    svc::SettingId id,
    const svc::SettingEdit& edit,
    const svc::IniScope& scope
) {
    const infra::OptRef<SettingsPort> port = access.port();
    const std::optional<os::RawMonotonicClock::time_point> now = access.now();
    if (!access.shown(id).enabled || !port || !now) {
        access.count_refusal();
        return Transition{};
    }
    const svc::IniEdit ask{.id = id, .scope = scope, .edit = edit};
    if (!port->trial().begin(ask, *now))
        return Transition{};
    return Transition::push(PageId::HdTrial, PageArg{id});
}

}
