// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_reader_plan.h"

#include <span>
#include <string>
#include <utility>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_rows/hd_header_row.h"
#include "ui/page_context.h"
#include "ui/page_launches.h"
#include "ui/reader_launch.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kLoading = "Loading...";
constexpr std::string_view kEmpty = "This document is empty.";
constexpr std::string_view kNotOnCard = "This file is no longer on the card.";
constexpr std::string_view kUnreadable = "This document could not be read.";
constexpr std::string_view kPrevious = "Previous page";
constexpr std::string_view kNext = "Next page";
constexpr std::string_view kPageWord = "Page ";

}

HdReaderState::HdReaderState(ReaderRequest doc)
    : doc_(std::move(doc)),
      format_(doc_.is_built_in() ? DocText::Format::Markdown : DocText::format_of(doc_.rel())) {
    TASTY_SEAT_BODY(HdReaderState);
}

HdReaderPlan::HdReaderPlan(const HdPlanInputs& in, ReaderRequest doc)
    : HdRowPlan<HdReaderState>(std::move(doc)) {
    TASTY_SEAT_BODY(HdReaderPlan);
    state_.paging_.at = state_.doc_.from();
    state_.paging_.back.assign(state_.doc_.back().begin(), state_.doc_.back().end());
    if (state_.doc_.is_built_in()) {
        show_(
            infra::affine::from_clamped(
                state_.doc_.built_in_text(),
                state_.paging_.at - proto::kFileStart
            ),
            true
        );
        return;
    }
    state_.page_.resize(app::DocReadLane::kPageBytes);
    ask_(state_.paging_.at, in.at);
    build_();
}

void HdReaderPlan::on_exit(PageCall& at) noexcept {
    TASTY_SEAT_BODY(HdReaderPlan);
    if (state_.out_.issued())
        at.ctx.doc_reads.forget(state_.out_);
}

PageId HdReaderPlan::id() const {
    TASTY_SEAT_BODY(HdReaderPlan);
    return PageId::HdReader;
}

std::string_view HdReaderPlan::title() const {
    TASTY_SEAT_BODY(HdReaderPlan);
    return state_.doc_.title();
}

Footnote HdReaderPlan::row_footnote(RowIndex, const PageView&) const {
    TASTY_SEAT_BODY(HdReaderPlan);
    Footnote note{};
    if (state_.doc_.is_built_in() || state_.showing_ != Showing::Lines)
        return note;
    const std::string page = std::string{kPageWord}
        + std::to_string(state_.paging_.back.size() + 1);
    (void)note.help.assign(page);
    return note;
}

Transition HdReaderPlan::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(HdReaderPlan);
    if (state_.ask_owed_) {
        ask_(state_.paging_.at, at);
        if (!state_.ask_owed_)
            build_();
        return Transition{};
    }
    if (!state_.out_.issued())
        return Transition{};
    const std::optional<app::DocReadLane::Answer> answer = at.ctx.doc_reads.take(
        state_.out_,
        std::as_writable_bytes(std::span{state_.page_})
    );
    if (!answer)
        return Transition{};
    state_.out_ = app::DocReadLane::Ticket{};
    if (answer->fault) {
        fail_(answer->fault->code == Errc::not_found ? kNotOnCard : kUnreadable);
        return Transition{};
    }
    show_(infra::affine::first(std::string_view{state_.page_}, answer->length), answer->ends);
    return Transition{};
}

void HdReaderPlan::ask_(proto::FileOffset from, PageCall& at) {
    TASTY_SEAT_BODY(HdReaderPlan);
    state_.showing_ = Showing::Loading;
    const Ex<app::DocReadLane::Ticket> ticket = at.ctx.doc_reads.ask(state_.doc_.rel(), from);
    if (ticket) {
        state_.out_ = *ticket;
        state_.ask_owed_ = false;
        return;
    }
    state_.ask_owed_ = ticket.error().code == Errc::would_block;
    if (!state_.ask_owed_) {
        state_.refusals_.add();
        fail_(kUnreadable);
    }
}

void HdReaderPlan::fail_(std::string_view why) {
    TASTY_SEAT_BODY(HdReaderPlan);
    state_.showing_ = Showing::Fault;
    state_.fault_ = why;
    state_.lines_.clear();
    build_();
}

void HdReaderPlan::show_(std::string_view bytes, bool ends) {
    TASTY_SEAT_BODY(HdReaderPlan);
    DocText::Page page = DocText::lay_out_page(bytes, state_.format_, ends, kLinesPerPage);
    state_.paging_.ends = (ends && page.taken.size() == bytes.size()) || page.taken.empty();
    state_.next_ = state_.paging_.at + proto::FileSize::of(std::span{page.taken});
    state_.lines_ = std::move(page.lines);
    state_.showing_ = Showing::Lines;
    build_();
}

void HdReaderPlan::build_() {
    TASTY_SEAT_BODY(HdReaderPlan);
    list_.clear();
    if (!state_.paging_.back.empty() && state_.showing_ != Showing::Loading)
        list_.add(std::make_unique<HdReaderState::TurnRow>(HdReaderState::Turn::Previous));
    switch (state_.showing_) {
        case Showing::Loading:
            list_.add(std::make_unique<LineRow>(kLoading));
            break;
        case Showing::Fault:
            list_.add(std::make_unique<LineRow>(state_.fault_));
            break;
        case Showing::Lines:
            if (state_.lines_.empty())
                list_.add(std::make_unique<LineRow>(kEmpty));
            for (const DocText::Line& line : state_.lines_) {
                if (line.kind == DocText::LineKind::Heading) {
                    list_.add(std::make_unique<HdHeaderRow>(line.text));
                } else {
                    list_.add(std::make_unique<LineRow>(line.text));
                }
            }
            if (!state_.paging_.ends)
                list_.add(std::make_unique<HdReaderState::TurnRow>(HdReaderState::Turn::Next));
            break;
    }
}

Transition HdReaderState::turn_(Turn turn, PageCall& at) {
    TASTY_SEAT_BODY(HdReaderState);
    if (!at.ctx.launches.reader) {
        refusals_.add();
        return Transition{};
    }
    std::vector<proto::FileOffset> back = paging_.back;
    proto::FileOffset to = next_;
    switch (turn) {
        case Turn::Previous:
            if (back.empty())
                return Transition{};
            to = back.back();
            back.pop_back();
            break;
        case Turn::Next:
            if (paging_.ends)
                return Transition{};
            back.push_back(paging_.at);
            break;
    }
    return at.ctx.launches.reader->open(PageId::HdReader, doc_.at(to, std::move(back)), true);
}

Row HdReaderPlan::LineRow::describe(const RowView&) const {
    TASTY_SEAT_BODY(LineRow);
    Row r{};
    r.kind = RowKind::Text;
    (void)r.label.assign(text_);
    return r;
}

Transition HdReaderPlan::LineRow::select(const RowCx&) {
    TASTY_SEAT_BODY(LineRow);
    return Transition{};
}

Row HdReaderState::TurnRow::describe(const HdReaderState&, const RowView&) const {
    TASTY_SEAT_BODY(TurnRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign(turn_ == Turn::Previous ? kPrevious : kNext);
    return r;
}

Transition HdReaderState::TurnRow::select(HdReaderState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(TurnRow);
    return s.turn_(turn_, cx.at);
}

}
