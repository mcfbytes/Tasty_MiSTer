// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_script_pane_plan.h"

#include <signal.h>

#include <algorithm>
#include <optional>
#include <utility>

#include "app/ui_request.h"
#include "infra/path_parts.h"
#include "os/child_process.h"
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
    Row r{};
    r.kind = kind;
    (void)r.label.assign(label);
    return r;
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

HdScriptPanePlan::HdScriptPanePlan(const HdPlanInputs& in, ScriptRequest script)
    : ctx_(in.ctx),
      script_(std::move(script)) {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    if (ctx_.script_output && ctx_.ui_requests) {
        app::UiRequest::RunScript ask{};
        if (ask.path.assign(script_.argv0()))
            run_ = push_tagged_ask(ctx_.ui_requests, ask);
    }
    broken_ = run_ == proto::kUncaused;
    if (broken_)
        refusals_.add();
    build_();
}

HdScriptPanePlan::~HdScriptPanePlan() = default;

PageId HdScriptPanePlan::id() const {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    return PageId::HdScriptPane;
}

std::string_view HdScriptPanePlan::title() const {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    const std::string_view name = infra::basename(script_.argv0());
    return name.empty() || adopted_ ? kTitle : name;
}

std::span<const std::reference_wrapper<IRow>> HdScriptPanePlan::rows() const {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    return refs_;
}

RowCount HdScriptPanePlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    return broken_ ? RowCount{} : kOneRow;
}

Footnote HdScriptPanePlan::footnote(const IRow&) const {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    Footnote note{};
    if (broken_) {
        (void)note.help.assign(kUnavailableHelp);
        return note;
    }
    switch (shown_.state) {
        case State::Idle:
            (void)note.help.assign(kStarting);
            break;
        case State::Running:
            (void)note.help.assign(adopted_ ? kOtherRunning : kRunning);
            break;
        case State::Stopping:
            (void)note.help.assign(kStopping);
            break;
        case State::Ended:
            say_ended(shown_.exit, note);
            break;
        case State::Failed:
            (void)note.help.assign(kNoStart);
            break;
    }
    return note;
}

Transition HdScriptPanePlan::on_tick() {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    if (broken_ || !ctx_.script_output)
        return Transition{};
    if (!reader_.take_if_changed(*ctx_.script_output, sample_))
        return Transition{};
    if (sample_.refused == run_ && sample_.run != run_) {
        run_ = sample_.run;
        adopted_ = true;
    }
    if (sample_.run == run_)
        shown_ = sample_;
    return Transition{};
}

RowCount HdScriptPanePlan::window_() const noexcept {
    return std::min(RowCount::truncating(shown_.held().size()), kWindowLines);
}

Transition HdScriptPanePlan::stop_() {
    if (!push_ask(ctx_.ui_requests, app::UiRequest::StopScript{.run = run_}))
        refusals_.add();
    return Transition{};
}

void HdScriptPanePlan::build_() {
    TASTY_SEAT_BODY(HdScriptPanePlan);
    rows_.clear();
    refs_.clear();
    if (broken_) {
        rows_.push_back(std::make_unique<ErrorRow>());
    } else {
        for (const RowIndex slot : ui::rows(kWindowLines))
            rows_.push_back(std::make_unique<LineRow>(*this, slot));
        rows_.push_back(std::make_unique<ActionRow>(*this));
    }
    for (const std::unique_ptr<IRow>& row : rows_)
        refs_.emplace_back(*row);
}

bool HdScriptPanePlan::LineRow::shown() const {
    TASTY_SEAT_BODY(LineRow);
    return plan_.window_().contains(slot_);
}

Row HdScriptPanePlan::LineRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(LineRow);
    const RowCount window = plan_.window_();
    if (!window.contains(slot_))
        return row_of(RowKind::Text, {});

    const RowSpan<const std::optional<app::ScriptOutput::Line>> held{plan_.shown_.held()};
    return row_of(RowKind::Text, held[row_after(held.size() - window) + slot_.before()]->view());
}

Transition HdScriptPanePlan::LineRow::select(const RowCx&) {
    TASTY_SEAT_BODY(LineRow);
    return Transition{};
}

Row HdScriptPanePlan::ActionRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ActionRow);
    switch (plan_.shown_.state) {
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

Transition HdScriptPanePlan::ActionRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ActionRow);
    if (plan_.shown_.live())
        return plan_.stop_();
    return Transition::pop();
}

Row HdScriptPanePlan::ErrorRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ErrorRow);
    return row_of(RowKind::Text, kUnavailable);
}

Transition HdScriptPanePlan::ErrorRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ErrorRow);
    return Transition::pop();
}

}
