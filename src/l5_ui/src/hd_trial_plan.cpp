// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/hd_trial_plan.h"

#include "app/hd/page_description.h"
#include "infra/decimal_text.h"
#include "os/clock.h"
#include "svc/config/setting_read.h"
#include "svc/config/setting_traits.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_words.h"
#include "ui/settings/settings_port.h"
#include "ui/settings/trial_session.h"
#include "ui/transition.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;
using Phase = TrialSession::Phase;

constexpr std::string_view kKeepLabel = "Keep";
constexpr std::string_view kGoBackLabel = "Go back";
constexpr RowIndex kGoBackRow{2};
constexpr std::string_view kDoneLabel = "OK";
constexpr std::string_view kUnavailableHelp = "Settings are unavailable; nothing was tried.";
constexpr std::string_view kTryingHelp = "Trying the new picture...";
constexpr std::string_view kOnTrialHelp = "Keep saves this picture. Back or waiting goes back.";
constexpr std::string_view
    kOnTrialLockHelp = "Locking takes up to 15 s. Keep saves; Back or waiting goes back.";
constexpr std::string_view kEndingHelp = "One moment...";
constexpr std::string_view
    kNoEffectHelp = "Saved. It does not change the picture now; if it is wrong, Rescue undoes it.";
constexpr std::string_view kNeedsGameHelp = "Saved. It works in games: try it there, where a "
                                            "question goes back by itself.";
constexpr std::string_view kBusyHelp = "Rescue holds the picture, so nothing was tried.";
constexpr std::string_view kRefusedHelp = "This value cannot be tried here; nothing changed.";
constexpr std::string_view kKeepFailedHelp = "Not saved; the previous picture is back.";

std::string_view refused_help(std::optional<app::TrialAnswer> answer) {
    if (answer == app::TrialAnswer::Busy)
        return kBusyHelp;
    if (answer == app::TrialAnswer::KeepFailed)
        return kKeepFailedHelp;
    return kRefusedHelp;
}

svc::SettingValue tried_value(svc::SettingId id, const svc::IniEdit& edit) {
    const std::optional<svc::SettingValue> value = edit.edit.value();
    return value ? *value : svc::setting_built_in(id);
}

}

HdTrialState::HdTrialState(const HdPlanInputs& in, svc::SettingId id) : id_(id) {
    TASTY_SEAT_BODY(HdTrialState);
    offered_ = in.at.ctx.settings && in.at.ctx.settings->trial().holds(id_);
}

HdTrialPlan::HdTrialPlan(const HdPlanInputs& in, svc::SettingId id)
    : HdRowPlan<HdTrialState>(in, id) {
    TASTY_SEAT_BODY(HdTrialPlan);
    list_.add(std::make_unique<HdTrialState::TrialRow>(HdTrialState::TrialRow::Kind::Value));
    list_.add(std::make_unique<HdTrialState::TrialRow>(HdTrialState::TrialRow::Kind::Keep));
    list_.add(std::make_unique<HdTrialState::TrialRow>(HdTrialState::TrialRow::Kind::GoBack));
}

void HdTrialPlan::on_exit(PageCall& at) noexcept {
    TASTY_SEAT_BODY(HdTrialPlan);

    if (at.ctx.settings && state_.offered_)
        at.ctx.settings->trial().abandon();
}

PageId HdTrialPlan::id() const {
    TASTY_SEAT_BODY(HdTrialPlan);
    return PageId::HdTrial;
}

PageFacts HdTrialPlan::facts() const {
    TASTY_SEAT_BODY(HdTrialPlan);
    PageFacts f{};
    f.allows_global_hotkeys = false;
    f.allows_cfg_switch = false;
    f.wake_every_round = true;
    return f;
}

std::string_view HdTrialPlan::title() const {
    TASTY_SEAT_BODY(HdTrialPlan);
    return "Keep this picture?";
}

Footnote HdTrialPlan::row_footnote(RowIndex, const PageView& at) const {
    TASTY_SEAT_BODY(HdTrialPlan);
    Footnote note{};
    (void)note.key_line.assign(svc::traits_of(state_.id_).ini_key);
    if (!at.ctx.settings || !state_.offered_) {
        (void)note.help.assign(kUnavailableHelp);
        return note;
    }
    const TrialSession& trial = at.ctx.settings->trial();
    switch (trial.phase()) {
        case Phase::Asked:
            (void)note.help.assign(kTryingHelp);
            break;
        case Phase::OnTrial:
            (void)note.help.assign(trial.waits_for_lock() ? kOnTrialLockHelp : kOnTrialHelp);
            break;
        case Phase::Ending:
            (void)note.help.assign(kEndingHelp);
            break;
        case Phase::NoEffect:
            (void)note.help.assign(
                trial.last_answer() == app::TrialAnswer::NeedsGame ? kNeedsGameHelp : kNoEffectHelp
            );
            break;
        case Phase::Refused:
            (void)note.help.assign(refused_help(trial.last_answer()));
            break;
        case Phase::Idle:
        case Phase::kCount:
            break;
    }
    return note;
}

std::optional<RowKey> HdTrialPlan::preferred_focus(const PageView&) const noexcept {
    TASTY_SEAT_BODY(HdTrialPlan);
    return row_key(kGoBackRow);
}

Transition HdTrialPlan::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(HdTrialPlan);
    if (!at.ctx.settings || !state_.offered_)
        return Transition::pop();
    const TrialSession& trial = at.ctx.settings->trial();
    switch (trial.phase()) {
        case Phase::Idle:
            return Transition::pop();
        case Phase::Asked:
        case Phase::OnTrial:
        case Phase::Ending:
        case Phase::kCount:
            return Transition{};
        case Phase::NoEffect:
        case Phase::Refused:
            break;
    }
    const std::optional<Time> now = state_.now_(at.view());
    if (!now) {
        if (trial.phase() == Phase::NoEffect)
            state_.refusals_.add();
        return Transition::pop();
    }
    if (!state_.settled_at_) {
        state_.settled_at_ = *now;

        if (trial.phase() == Phase::NoEffect && !at.ctx.settings->set(trial.edit(), *now))
            state_.refusals_.add();
        return Transition{};
    }
    return *now >= *state_.settled_at_ + kNoteShown ? Transition::pop() : Transition{};
}

infra::Tally HdTrialPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdTrialPlan);
    return state_.refusals_;
}

bool HdTrialState::trying_(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(HdTrialState);
    return offered_ && at.ctx.settings && at.ctx.settings->trial().live();
}

bool HdTrialState::settled_(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(HdTrialState);
    if (!offered_ || !at.ctx.settings)
        return false;
    const Phase phase = at.ctx.settings->trial().phase();
    return phase == Phase::NoEffect || phase == Phase::Refused;
}

std::optional<HdTrialState::Time> HdTrialState::now_(const PageView& at) const {
    TASTY_SEAT_BODY(HdTrialState);
    if (!at.ctx.clock)
        return std::nullopt;
    return at.ctx.clock->now();
}

std::optional<RowKey> HdTrialState::TrialRow::key() const {
    TASTY_SEAT_BODY(TrialRow);
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_enum(kind_));
}

Row HdTrialState::TrialRow::describe(const HdTrialState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(TrialRow);
    Row r{};
    const infra::OptRef<SettingsPort> port = cx.at.ctx.settings;
    const std::optional<Phase> phase = port ? std::optional<Phase>{port->trial().phase()}
                                            : std::nullopt;
    switch (kind_) {
        case Kind::Value:
            r.kind = RowKind::ReadOut;
            (void)r.label.assign(words_of(s.id_).label);
            if (port && s.offered_)
                (void)r.value.assign(
                    setting_value_label(s.id_, tried_value(s.id_, port->trial().edit())).view()
                );
            break;
        case Kind::Keep:
            r.kind = RowKind::Action;
            (void)r.label.assign(kKeepLabel);
            r.enabled = s.trying_(cx.at) && phase == Phase::OnTrial;
            break;
        case Kind::GoBack: {
            r.kind = RowKind::Action;
            const bool settled = s.settled_(cx.at);
            (void)r.label.assign(settled ? kDoneLabel : kGoBackLabel);
            r.enabled = settled
                || (s.trying_(cx.at) && (phase == Phase::Asked || phase == Phase::OnTrial));
            const std::optional<Time> now = s.now_(cx.at);
            const std::optional<std::chrono::seconds> left = port && now ? port->trial().left(*now)
                                                                         : std::nullopt;
            if (left && s.offered_) {
                (void)r.value.assign(infra::DecimalText{left->count()}.view());
            }
            break;
        }
    }
    return r;
}

Transition HdTrialState::TrialRow::select(HdTrialState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(TrialRow);
    const infra::OptRef<SettingsPort> port = cx.at.ctx.settings;
    switch (kind_) {
        case Kind::Value:
            return Transition{};
        case Kind::Keep:

            if (port && s.offered_)
                (void)port->trial().keep();
            return Transition{};
        case Kind::GoBack:
            if (s.settled_(cx.at.view()) || !port || !s.offered_)
                return Transition::pop();
            (void)port->trial().revert();
            return Transition{};
    }
    return Transition{};
}

}
