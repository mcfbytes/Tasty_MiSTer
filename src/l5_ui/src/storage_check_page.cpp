// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/storage_check_page.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <span>
#include <string_view>

#include "app/hd/page_description.h"
#include "app/ui_request.h"
#include "infra/decimal_text.h"
#include "os/clock.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/draw_classic.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/ui_event.h"

namespace mister::ui {
namespace {

using Act = StorageCheckPage::Row;
using TextLine = StorageCheckPage::Line;
using TextLines = StorageCheckPage::Lines;

constexpr std::string_view kTitle = "Check storage";
constexpr std::array<Act, 5>
    kRowOrder{Act::CheckNow, Act::Stop, Act::Repair, Act::CancelRepair, Act::Back};
static_assert(kRowOrder.size() == infra::ordinal(Act::kCount), "every row is drawn");

[[nodiscard]] constexpr std::string_view label_of(Act row) noexcept {
    switch (row) {
        case Act::CheckNow:
            return "Check now";
        case Act::Stop:
            return "Stop";
        case Act::Repair:
            return "Repair at next start";
        case Act::CancelRepair:
            return "Cancel repair";
        case Act::Back:
            return "Back";
        case Act::kCount:
            break;
    }
    return {};
}

[[nodiscard]] constexpr RowIndex index_of(Act row) noexcept {
    return RowIndex::truncating(infra::ordinal(row));
}

constexpr os::ChildProcessExit::ExitStatus kProblemsFound{4};

constexpr std::string_view kScheduledYes = "Repair on next boot : YES";
constexpr std::string_view kScheduledNo = "Repair on next boot : no";
constexpr std::string_view kLastRepair = "Last repair attempt : ";
constexpr std::string_view kNoneRecorded = "none recorded";
constexpr std::string_view kErrorWord = "ERROR";
constexpr std::string_view kCorruptedWord = "corrupted";

constexpr std::array<std::string_view, 4>
    kRepairBody{"", "  Repair the SD card at the", "  next start?", "  Do not power off then."};
constexpr std::array<std::string_view, 2> kRepairChoices{"             yes", "             no"};
constexpr RowIndex kYes{0};
constexpr RowIndex kNo{1};

void add(TextLines& out, std::string_view text) noexcept {
    TextLine line{};
    (void)line.assign(text);
    (void)out.try_push_back(line);
}

void add_wrapped(TextLines& out, std::string_view text) noexcept {
    constexpr std::size_t kWidth = TextLine::kBufSize - 1;
    if (text.size() > kWidth) {
        const std::size_t blank = text.rfind(' ', kWidth);
        const std::size_t cut = blank == std::string_view::npos || blank == 0 ? kWidth : blank;
        add(out, text.substr(0, cut));
        text.remove_prefix(std::min(text.find_first_not_of(' ', cut), text.size()));
    }
    add(out, text);
}

}

StorageCheckPage::StorageCheckPage(app::CardChecker checker) noexcept : checker_(checker) {
    if (checker_ == app::CardChecker::None)
        focus_ = Row::Back;
}

PageId StorageCheckPage::id() const {
    TASTY_SEAT_BODY(StorageCheckPage);
    return PageId::StorageCheck;
}

PageFacts StorageCheckPage::facts() const {
    TASTY_SEAT_BODY(StorageCheckPage);
    PageFacts f = kDefaultPageFacts;
    f.wake_every_round = true;
    return f;
}

infra::Tally StorageCheckPage::refusals() const noexcept {
    TASTY_SEAT_BODY(StorageCheckPage);
    return refusals_;
}

bool StorageCheckPage::shown_(Row row) const noexcept {
    const bool idle = !pending_ && !other_;
    const bool helper = checker_ == app::CardChecker::Helper;
    switch (row) {
        case Row::CheckNow:
            return checker_ != app::CardChecker::None
                && !other_
                && (!pending_ || pending_ == app::CardCheckStep::Status);
        case Row::Stop:
            return other_ || pending_ == app::CardCheckStep::Check;
        case Row::Repair:
            return helper && idle && result_ == Result::Problems && scheduled_ != true;
        case Row::CancelRepair:
            return helper && idle && scheduled_ == true;
        case Row::Back:
            return true;
        case Row::kCount:
            break;
    }
    return false;
}

bool StorageCheckPage::greyed_(Row row) const noexcept {
    return row == Row::CheckNow && pending_ == app::CardCheckStep::Status;
}

void StorageCheckPage::keep_focus_() noexcept {
    if (shown_(focus_))
        return;
    for (const Row row : kRowOrder) {
        if (!shown_(row))
            continue;
        focus_ = row;
        return;
    }
}

MenuMask StorageCheckPage::mask(const PageView&) const {
    TASTY_SEAT_BODY(StorageCheckPage);
    MenuMask m{};
    for (const Row row : kRowOrder) {
        if (shown_(row))
            m = m.with(index_of(row));
    }
    return m;
}

void StorageCheckPage::set_selection(RowIndex index, PageCall&) {
    TASTY_SEAT_BODY(StorageCheckPage);
    for (const Row row : kRowOrder) {
        if (index_of(row) == index && shown_(row))
            focus_ = row;
    }
}

RowIndex StorageCheckPage::selection() const {
    TASTY_SEAT_BODY(StorageCheckPage);
    return index_of(focus_);
}

StorageCheckPage::Lines StorageCheckPage::lines() const noexcept {
    TASTY_SEAT_BODY(StorageCheckPage);
    Lines out{};
    const bool plain = checker_ == app::CardChecker::Plain;
    if (checker_ == app::CardChecker::None) {
        add(out, "This Linux has no card");
        add(out, "check tool.");
        add(out, "Check it on a computer.");
        return out;
    }
    if (other_) {
        add(out, "Another script is still");
        add(out, "running.");
    } else if (pending_ == app::CardCheckStep::Check) {
        add(out, "Checking the card...");
        if (started_) {
            Line seconds{};
            (void)seconds.assign(infra::DecimalText{elapsed_.count()}.view());
            (void)seconds.append(" seconds so far.");
            add(out, seconds.view());
        }
        add(out, "You can leave this page.");
    } else if (pending_ == app::CardCheckStep::Schedule || pending_ == app::CardCheckStep::Cancel) {
        add(out, "Please wait...");
    } else {
        switch (result_) {
            case Result::None:
                add(out, "Check the SD card for");
                add(out, "errors. Nothing is changed.");
                break;
            case Result::Clean:
                add(out, "No problems found.");
                break;
            case Result::Problems:
                add(out, "Problems were found.");
                add(out, "The card was in use, so this");
                add(out, "may be a false alarm.");
                if (plain)
                    add(out, "Repair it on a computer.");
                break;
            case Result::Unfinished:
                add(out, "The check did not finish.");
                if (plain)
                    add(out, "Check it on a computer.");
                break;
            case Result::Stopped:
                add(out, "The check was stopped.");
                break;
            case Result::NotStarted:
                add(out, "The check could not start.");
                break;
            case Result::RepairNotSet:
                add(out, "The repair was not set.");
                break;
        }

        if (scheduled_ != true) {
            for (const TextLine& found : found_)
                add(out, found.view());
        }
    }
    if (scheduled_ == true) {
        add(out, "The card is repaired at the");
        add(out, "next start. Use Reboot.");
    }
    if (!last_repair_.empty()) {
        add(out, "Last repair:");
        add_wrapped(out, last_repair_.view());
    }
    return out;
}

void StorageCheckPage::ask_(app::CardCheckStep step, PageCall& at) {
    proto::CorrelationTag tag = proto::kUncaused;

    if (!app::needs_the_menu(step) || at.ctx.session.front_end_live())
        tag = push_tagged_ask(
            at.ctx.ui_requests,
            app::UiRequest::CheckStorage{.step = step, .checker = checker_}
        );
    if (tag == proto::kUncaused) {
        refusals_.add();
        if (step == app::CardCheckStep::Check)
            result_ = Result::NotStarted;
        if (step == app::CardCheckStep::Schedule)
            result_ = Result::RepairNotSet;
        return;
    }
    run_ = tag;
    pending_ = step;
    other_ = false;
    if (step != app::CardCheckStep::Check)
        return;
    result_ = Result::None;
    found_.clear();
    elapsed_ = std::chrono::seconds{};
    started_.reset();
    if (at.ctx.clock)
        started_ = at.ctx.clock->now();
}

void StorageCheckPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(StorageCheckPage);

    if (reader_.take_if_changed(at.ctx.script_output, sample_)) {
        if (sample_.card == app::CardCheckStep::Check) {
            run_ = sample_.run;
            if (sample_.live())
                pending_ = app::CardCheckStep::Check;
            else if (sample_.over())
                judge_(sample_);
        } else if (sample_.live() && !sample_.card) {
            run_ = sample_.run;
            other_ = true;
        }
    }
    if (!pending_ && !other_ && checker_ == app::CardChecker::Helper)
        ask_(app::CardCheckStep::Status, at);
    keep_focus_();
}

void StorageCheckPage::judge_(const app::ScriptOutput& body) noexcept {
    found_.clear();
    if (body.state == app::ScriptOutput::State::Failed) {
        result_ = Result::NotStarted;
    } else if (body.exit.signalled()) {
        result_ = Result::Stopped;
    } else if (body.exit.succeeded()) {
        result_ = Result::Clean;
    } else {
        result_ = body.exit.exited_with(kProblemsFound) ? Result::Problems : Result::Unfinished;

        const std::span<const std::optional<app::ScriptOutput::Line>> held = body.held();
        for (std::size_t i = held.size(); i > 0 && found_.size() < kFoundLines; --i) {
            const std::string_view text = held[i - 1]->view();
            if (!text.contains(kErrorWord) && !text.contains(kCorruptedWord))
                continue;
            Line line{};
            (void)line.assign(text);
            (void)found_.try_push_back(line);
        }
        std::reverse(found_.begin(), found_.end());
    }
}

void StorageCheckPage::read_status_(const app::ScriptOutput& body) noexcept {
    scheduled_.reset();
    last_repair_.clear();
    for (const std::optional<app::ScriptOutput::Line>& held : body.held()) {
        const std::string_view text = held->view();
        if (text.contains(kScheduledYes))
            scheduled_ = true;
        if (text.contains(kScheduledNo))
            scheduled_ = false;
        const std::size_t at = text.find(kLastRepair);
        if (at == std::string_view::npos)
            continue;
        const std::string_view said = text.substr(at + kLastRepair.size());
        (void)last_repair_.assign(said == kNoneRecorded ? std::string_view{"none"} : said);
    }
}

void StorageCheckPage::finished_(const app::ScriptOutput& body, PageCall& at) {
    const std::optional<app::CardCheckStep> step = pending_;
    pending_.reset();
    const bool helper = checker_ == app::CardChecker::Helper;
    if (other_ || !step) {
        other_ = false;
        if (helper)
            ask_(app::CardCheckStep::Status, at);
        return;
    }
    const bool worked = body.state == app::ScriptOutput::State::Ended && body.exit.succeeded();
    switch (*step) {
        case app::CardCheckStep::Status:
            if (worked)
                read_status_(body);
            return;
        case app::CardCheckStep::Check:
            judge_(body);
            break;
        case app::CardCheckStep::Schedule:
            if (!worked)
                result_ = Result::RepairNotSet;
            break;
        case app::CardCheckStep::Cancel:
            break;
    }
    if (helper)
        ask_(app::CardCheckStep::Status, at);
}

void StorageCheckPage::follow_(PageCall& at) {
    if (!reader_.take_if_changed(at.ctx.script_output, sample_))
        return;
    if (run_ == proto::kUncaused)
        return;

    if (sample_.refused == run_ && sample_.run != run_) {
        run_ = sample_.run;
        other_ = !sample_.card;
        pending_ = sample_.card;
        started_.reset();
    }
    if (sample_.run != run_ || (!pending_ && !other_) || !sample_.over())
        return;
    finished_(sample_, at);
}

Transition StorageCheckPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(StorageCheckPage);

    if (!at.ctx.session.front_end_live())
        return Transition::pop();
    follow_(at);
    if (pending_ == app::CardCheckStep::Check && started_ && at.ctx.clock)
        elapsed_ = std::chrono::duration_cast<std::chrono::seconds>(
            at.ctx.clock->now() - *started_
        );
    keep_focus_();
    return Transition{};
}

Transition StorageCheckPage::ask_repair_(PageCall& at) {
    if (!at.ctx.launches.confirm) {
        refusals_.add();
        return Transition{};
    }
    ConfirmPage::Spec ask{};
    ask.title = kTitle;
    ask.body = kRepairBody;
    ask.choices = kRepairChoices;
    asked_ = at.ctx.launches.confirm->mint();
    ask.ask = asked_;
    ask.initial = kNo;
    return at.ctx.launches.confirm->open(PageId::Confirm, ask);
}

std::optional<Transition> StorageCheckPage::on_answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(StorageCheckPage);
    const auto confirmed = answer.answering<ConfirmAnswer>(asked_);
    if (!confirmed)
        return std::nullopt;
    if (confirmed->choice == std::optional{kYes})
        ask_(app::CardCheckStep::Schedule, at);
    keep_focus_();
    return Transition::pop();
}

Transition StorageCheckPage::act_(PageCall& at) {
    if (!shown_(focus_) || greyed_(focus_))
        return Transition{};
    switch (focus_) {
        case Row::CheckNow:
            ask_(app::CardCheckStep::Check, at);

            if (pending_ == app::CardCheckStep::Check)
                focus_ = Row::Back;
            break;
        case Row::Stop:
            if (!push_ask(at.ctx.ui_requests, app::UiRequest::StopScript{.run = run_}))
                refusals_.add();
            break;
        case Row::Repair:
            return ask_repair_(at);
        case Row::CancelRepair:
            ask_(app::CardCheckStep::Cancel, at);
            break;
        case Row::Back:
            return Transition::pop();
        case Row::kCount:
            break;
    }
    keep_focus_();
    return Transition{};
}

Transition StorageCheckPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(StorageCheckPage);

    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Back | UiEvent::Left}))
        return Transition::pop();
    if (!ev.buttons.intersects({UiEvent::Select}))
        return Transition{};
    return act_(at);
}

bool StorageCheckPage::walk(PageWalk& out, const PageView&) const {
    TASTY_SEAT_BODY(StorageCheckPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowNone;
    RowCount next{};
    RowCount hd_rows{};

    const auto put = [&out, &next](const PageRow& row) {
        (void)out.push(row);
        next += kOneRow;
    };
    const auto blank_until = [&put, &next](RowCount end) {
        while (next < end) {
            PageRow row;
            row.classic = classic_row(osd_row_at(next), {});
            put(row);
        }
    };
    const auto text_row = [](std::string_view text) noexcept {
        FixedStr<kClassicRowCap, StrFit::Clip> padded{};
        (void)padded.assign(" ");
        (void)padded.append(text);
        return padded;
    };

    blank_until(kOneRow);
    for (const Line& line : lines()) {
        PageRow row;
        row.classic = classic_row(osd_row_at(next), text_row(line.view()).view());
        row.has_hd = true;
        row.hd = app::hd::PageDescription::Row::of(
            app::hd::PageDescription::RowKind::Text,
            line.view()
        );
        hd_rows += kOneRow;
        put(row);
    }
    RowCount actions{};
    for (const Row act : kRowOrder) {
        if (shown_(act))
            actions += kOneRow;
    }
    blank_until(kFullOsdRows - actions);
    for (const Row act : kRowOrder) {
        if (!shown_(act))
            continue;
        const bool focused = act == focus_;
        const bool greyed = greyed_(act);
        PageRow row;
        row.classic = classic_row(
            osd_row_at(next),
            text_row(label_of(act)).view(),
            ClassicMarks{.inverted = focused, .stippled = greyed}
        );
        row.has_hd = true;
        row.hd = app::hd::PageDescription::Row::of(
            app::hd::PageDescription::RowKind::Action,
            label_of(act)
        );
        row.hd.selected = focused;
        row.hd.enabled = !greyed;
        hd_rows += kOneRow;
        put(row);
    }
    out.page.total = hd_rows;
    return true;
}

std::unique_ptr<Page> make_storage_check_page(app::CardChecker checker) {
    return std::make_unique<StorageCheckPage>(checker);
}

}
