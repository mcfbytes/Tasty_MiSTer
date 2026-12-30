// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_script_pane_plan.h"

#include <signal.h>

#include <algorithm>
#include <optional>
#include <utility>

#include "app/ui_request.h"
#include "infra/path_parts.h"
#include "os/child_process_exit.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;
using State = app::ScriptOutput::State;
using Exit = os::ChildProcessExit;

constexpr std::string_view kTitle = "Scripts";
constexpr std::string_view kStop = "Stop";
constexpr std::string_view kForceStop = "Force stop";
constexpr std::string_view kClose = "Close";
constexpr std::string_view kUnavailable = "Scripts cannot run here";
constexpr std::string_view kUnavailableHelp = "This menu cannot start scripts. Back closes it.";
constexpr std::string_view kStarting = "Starting the script.";
constexpr std::string_view kRunning = "The script is running. Stop ends it.";
constexpr std::string_view kOtherRunning = "Another script is still running. Stop ends it.";
constexpr std::string_view kStopping = "Stopping the script. Force stop ends it at once.";
constexpr std::string_view kFinished = "The script finished.";
constexpr std::string_view kExitedWith = "The script ended with status ";
constexpr std::string_view kStopped = "The script was stopped.";
constexpr std::string_view kSignalled = "The script ended on signal ";
constexpr std::string_view kEndUnknown = "The script ended; its status is not known.";
constexpr std::string_view kNoStart = "The script could not start.";

Row row_of(RowKind kind, std::string_view label) {
    return Row::of(kind, label);
}

bool stopped_by_us(Exit::SignalNumber sig) noexcept {
    return sig == Exit::SignalNumber{SIGTERM} || sig == Exit::SignalNumber{SIGKILL};
}

void say_ended(const Exit& exit, Footnote& note) {
    if (exit.succeeded()) {
        (void)note.help.assign(kFinished);
    } else if (const std::optional<Exit::ExitStatus> status = exit.exit_status()) {
        (void)note.help.assign(kExitedWith);
        (void)note.help.append(status->text().view());
        (void)note.help.append(".");
    } else if (const std::optional<Exit::SignalNumber> sig = exit.signal()) {
        if (stopped_by_us(*sig)) {
            (void)note.help.assign(kStopped);
        } else {
            (void)note.help.assign(kSignalled);
            (void)note.help.append(sig->text().view());
            (void)note.help.append(".");
        }
    } else {
        (void)note.help.assign(kEndUnknown);
    }
}

}

HdScriptPaneState::HdScriptPaneState(ScriptRequest script) : script_(std::move(script)) {
    TASTY_SEAT_BODY(HdScriptPaneState);
}

HdScriptPanePlan::HdScriptPanePlan(const HdPlanInputs& in, ScriptRequest script)
    : HdRowPlan<HdScriptPaneState>(std::move(script)) {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    if (in.at.ctx.ui_requests) {
        app::UiRequest::RunScript ask{};
        if (ask.path.assign(state_.script_.argv0()))
            state_.run_ = push_tagged_ask(in.at.ctx.ui_requests, ask);
    }
    state_.broken_ = state_.run_ == proto::kUncaused;
    if (state_.broken_)
        state_.refusals_.add();
    build_();
}

HdScriptPanePlan::~HdScriptPanePlan() = default;

PageId HdScriptPanePlan::id() const {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    return PageId::HdScriptPane;
}

std::string_view HdScriptPanePlan::title() const {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    const std::string_view name = infra::basename(state_.script_.argv0());
    return name.empty() || state_.adopted_ ? kTitle : name;
}

RowCount HdScriptPanePlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    return state_.broken_ ? RowCount{} : kOneRow;
}

Footnote HdScriptPanePlan::row_footnote(RowIndex, const PageView&) const {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    Footnote note{};
    if (state_.broken_) {
        (void)note.help.assign(kUnavailableHelp);
        return note;
    }
    switch (state_.shown_.state) {
        case State::Idle:
            (void)note.help.assign(kStarting);
            break;
        case State::Running:
            (void)note.help.assign(state_.adopted_ ? kOtherRunning : kRunning);
            break;
        case State::Stopping:
            (void)note.help.assign(kStopping);
            break;
        case State::Ended:
            say_ended(state_.shown_.exit, note);
            break;
        case State::Failed:
            (void)note.help.assign(kNoStart);
            break;
    }
    return note;
}

Transition HdScriptPanePlan::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    if (state_.broken_)
        return Transition{};
    if (!state_.reader_.take_if_changed(at.ctx.script_output, state_.sample_))
        return Transition{};
    if (state_.sample_.refused == state_.run_ && state_.sample_.run != state_.run_) {
        state_.run_ = state_.sample_.run;
        state_.adopted_ = true;
    }
    if (state_.sample_.run == state_.run_)
        state_.shown_ = state_.sample_;
    return Transition{};
}

RowCount HdScriptPaneState::window_() const noexcept {
    return std::min(RowCount::truncating(shown_.held().size()), kWindowLines);
}

Transition HdScriptPaneState::stop_(PageCall& at) {
    if (!push_ask(at.ctx.ui_requests, app::UiRequest::StopScript{.run = run_}))
        refusals_.add();
    return Transition{};
}

void HdScriptPanePlan::build_() {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    list_.clear();
    if (state_.broken_) {
        list_.add(std::make_unique<ErrorRow>());
    } else {
        for (const RowIndex slot : ui::rows(HdScriptPaneState::kWindowLines))
            list_.add(std::make_unique<HdScriptPaneState::LineRow>(slot));
        list_.add(std::make_unique<HdScriptPaneState::ActionRow>());
    }
}

bool HdScriptPaneState::LineRow::shown(const HdScriptPaneState& s, const RowView&) const {
    TASTY_SEAT_BODY(LineRow);
    return s.window_().contains(slot_);
}

Row HdScriptPaneState::LineRow::describe(const HdScriptPaneState& s, const RowView&) const {
    TASTY_SEAT_BODY(LineRow);
    const RowCount window = s.window_();
    if (!window.contains(slot_))
        return row_of(RowKind::Text, {});

    const RowSpan<const std::optional<app::ScriptOutput::Line>> held{s.shown_.held()};
    return row_of(RowKind::Text, held[row_after(held.size() - window) + slot_.before()]->view());
}

Transition HdScriptPaneState::LineRow::select(HdScriptPaneState&, const RowCx&) {
    TASTY_SEAT_BODY(LineRow);
    return Transition{};
}

Row HdScriptPaneState::ActionRow::describe(const HdScriptPaneState& s, const RowView&) const {
    TASTY_SEAT_BODY(ActionRow);
    switch (s.shown_.state) {
        case State::Running:
            return row_of(RowKind::Action, kStop);
        case State::Stopping:
            return row_of(RowKind::Action, kForceStop);
        case State::Idle:
        case State::Ended:
        case State::Failed:
            break;
    }
    return row_of(RowKind::Action, kClose);
}

Transition HdScriptPaneState::ActionRow::select(HdScriptPaneState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ActionRow);
    if (s.shown_.live())
        return s.stop_(cx.at);
    return Transition::pop();
}

Row HdScriptPanePlan::ErrorRow::describe(const RowView&) const {
    TASTY_SEAT_BODY(ErrorRow);
    return row_of(RowKind::Text, kUnavailable);
}

Transition HdScriptPanePlan::ErrorRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ErrorRow);
    return Transition::pop();
}

}
