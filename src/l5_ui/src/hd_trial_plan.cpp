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
constexpr std::string_view kDoneLabel = "OK";
constexpr std::string_view kUnavailableHelp = "Settings are unavailable; nothing was tried.";
constexpr std::string_view kTryingHelp = "Trying the new picture...";
constexpr std::string_view kOnTrialHelp = "Keep saves this picture. Back or waiting goes back.";
constexpr std::string_view kEndingHelp = "One moment...";
constexpr std::string_view
    kNoEffectHelp = "Saved. It does not change the picture now; if it is wrong, Rescue undoes it.";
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

Transition open_trial(
    SettingAccess& access,
    svc::SettingId id,
    const svc::SettingEdit& edit,
    const svc::IniScope& scope
) {
    const infra::OptRef<SettingsPort> port = access.port();
    const std::optional<HdTrialPlan::Time> now = access.now();
    if (!access.shown(id).enabled || !port || !now) {
        access.count_refusal();
        return Transition{};
    }
    const svc::IniEdit ask{.id = id, .scope = scope, .edit = edit};
    if (!port->trial().begin(ask, *now))
        return Transition{};
    return Transition::push(PageId::HdTrial, PageArg{id});
}

HdTrialPlan::HdTrialPlan(const HdPlanInputs& in, svc::SettingId id)
    : id_(id),
      port_(in.ctx.settings),
      clock_(in.ctx.clock) {
    TASTY_SEAT_BODY(HdTrialPlan);
    offered_ = port_ && port_->trial().holds(id_);
}

HdTrialPlan::~HdTrialPlan() {

    if (port_ && offered_)
        port_->trial().abandon();
}

PageId HdTrialPlan::id() const {
    TASTY_SEAT_BODY(HdTrialPlan);
    return PageId::HdTrial;
}

PageFacts HdTrialPlan::facts() const {
    TASTY_SEAT_BODY(HdTrialPlan);
    PageFacts f{};
    f.allows_global_hotkeys = false;
    f.allows_popups = false;
    f.allows_cfg_switch = false;
    f.wake_every_round = true;
    return f;
}

std::string_view HdTrialPlan::title() const {
    TASTY_SEAT_BODY(HdTrialPlan);
    return "Keep this picture?";
}

std::span<const std::reference_wrapper<IRow>> HdTrialPlan::rows() const {
    TASTY_SEAT_BODY(HdTrialPlan);
    return rows_;
}

Footnote HdTrialPlan::footnote(const IRow&) const {
    TASTY_SEAT_BODY(HdTrialPlan);
    Footnote note{};
    (void)note.key_line.assign(svc::traits_of(id_).ini_key);
    if (!port_ || !offered_) {
        (void)note.help.assign(kUnavailableHelp);
        return note;
    }
    const TrialSession& trial = port_->trial();
    switch (trial.phase()) {
        case Phase::Asked:
            (void)note.help.assign(kTryingHelp);
            break;
        case Phase::OnTrial:
            (void)note.help.assign(kOnTrialHelp);
            break;
        case Phase::Ending:
            (void)note.help.assign(kEndingHelp);
            break;
        case Phase::NoEffect:
            (void)note.help.assign(kNoEffectHelp);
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

std::optional<RowKey> HdTrialPlan::preferred_focus() const noexcept {
    TASTY_SEAT_BODY(HdTrialPlan);
    return back_row_.key();
}

Transition HdTrialPlan::on_tick() {
    TASTY_SEAT_BODY(HdTrialPlan);
    if (!port_ || !offered_)
        return Transition::pop();
    const TrialSession& trial = port_->trial();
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
    const std::optional<Time> now = now_();
    if (!now) {
        if (trial.phase() == Phase::NoEffect)
            refusals_.add();
        return Transition::pop();
    }
    if (!settled_at_) {
        settled_at_ = *now;

        if (trial.phase() == Phase::NoEffect && !port_->set(trial.edit(), *now))
            refusals_.add();
        return Transition{};
    }
    return *now >= *settled_at_ + kNoteShown ? Transition::pop() : Transition{};
}

infra::Tally HdTrialPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdTrialPlan);
    return refusals_;
}

bool HdTrialPlan::trying_() const noexcept {
    TASTY_SEAT_BODY(HdTrialPlan);
    return offered_ && port_ && port_->trial().live();
}

bool HdTrialPlan::settled_() const noexcept {
    TASTY_SEAT_BODY(HdTrialPlan);
    if (!offered_ || !port_)
        return false;
    const Phase phase = port_->trial().phase();
    return phase == Phase::NoEffect || phase == Phase::Refused;
}

std::optional<HdTrialPlan::Time> HdTrialPlan::now_() const {
    TASTY_SEAT_BODY(HdTrialPlan);
    if (!clock_)
        return std::nullopt;
    return clock_->now();
}

std::optional<RowKey> HdTrialPlan::TrialRow::key() const {
    TASTY_SEAT_BODY(TrialRow);
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_enum(kind_));
}

Row HdTrialPlan::TrialRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(TrialRow);
    Row r{};
    const infra::OptRef<SettingsPort> port = plan_.port_;
    const std::optional<Phase> phase = port ? std::optional<Phase>{port->trial().phase()}
                                            : std::nullopt;
    switch (kind_) {
        case Kind::Value:
            r.kind = RowKind::ReadOut;
            (void)r.label.assign(words_of(plan_.id_).label);
            if (port && plan_.offered_)
                (void)r.value.assign(
                    setting_value_label(plan_.id_, tried_value(plan_.id_, port->trial().edit()))
                        .view()
                );
            break;
        case Kind::Keep:
            r.kind = RowKind::Action;
            (void)r.label.assign(kKeepLabel);
            r.enabled = plan_.trying_() && phase == Phase::OnTrial;
            break;
        case Kind::GoBack: {
            r.kind = RowKind::Action;
            const bool settled = plan_.settled_();
            (void)r.label.assign(settled ? kDoneLabel : kGoBackLabel);
            r.enabled = settled
                || (plan_.trying_() && (phase == Phase::Asked || phase == Phase::OnTrial));
            const std::optional<Time> now = plan_.now_();
            const std::optional<std::chrono::seconds> left = port && now ? port->trial().left(*now)
                                                                         : std::nullopt;
            if (left && plan_.offered_) {
                (void)r.value.assign(infra::DecimalText{left->count()}.view());
            }
            break;
        }
    }
    return r;
}

Transition HdTrialPlan::TrialRow::select(const RowCx&) {
    TASTY_SEAT_BODY(TrialRow);
    const infra::OptRef<SettingsPort> port = plan_.port_;
    switch (kind_) {
        case Kind::Value:
            return Transition{};
        case Kind::Keep:

            if (port && plan_.offered_)
                (void)port->trial().keep();
            return Transition{};
        case Kind::GoBack:
            if (plan_.settled_() || !port || !plan_.offered_)
                return Transition::pop();
            (void)port->trial().revert();
            return Transition{};
    }
    return Transition{};
}

}
