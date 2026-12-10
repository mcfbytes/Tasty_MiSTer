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
constexpr std::string_view kNoLane = "Documents cannot be read right now.";
constexpr std::string_view kNotOnCard = "This file is no longer on the card.";
constexpr std::string_view kUnreadable = "This document could not be read.";
constexpr std::string_view kPrevious = "Previous page";
constexpr std::string_view kNext = "Next page";
constexpr std::string_view kPageWord = "Page ";

}

HdReaderPlan::HdReaderPlan(const HdPlanInputs& in, ReaderRequest doc)
    : ctx_(in.ctx),
      doc_(std::move(doc)),
      format_(doc_.is_built_in() ? DocText::Format::Markdown : DocText::format_of(doc_.rel())) {
    TASTY_SEAT_BODY(HdReaderPlan);
    paging_.at = doc_.from();
    paging_.back.assign(doc_.back().begin(), doc_.back().end());
    if (doc_.is_built_in()) {
        show_(
            infra::affine::from_clamped(doc_.built_in_text(), paging_.at - proto::kFileStart),
            true
        );
        return;
    }
    page_.resize(app::DocReadLane::kPageBytes);
    ask_(paging_.at);
    build_();
}

HdReaderPlan::~HdReaderPlan() {
    TASTY_SEAT_BODY(HdReaderPlan);
    if (out_.issued() && ctx_.doc_reads)
        ctx_.doc_reads->forget(out_);
}

PageId HdReaderPlan::id() const {
    TASTY_SEAT_BODY(HdReaderPlan);
    return PageId::HdReader;
}

std::string_view HdReaderPlan::title() const {
    TASTY_SEAT_BODY(HdReaderPlan);
    return doc_.title();
}

std::span<const std::reference_wrapper<IRow>> HdReaderPlan::rows() const {
    TASTY_SEAT_BODY(HdReaderPlan);
    return refs_;
}

Footnote HdReaderPlan::footnote(const IRow&) const {
    TASTY_SEAT_BODY(HdReaderPlan);
    Footnote note{};
    if (doc_.is_built_in() || showing_ != Showing::Lines)
        return note;
    const std::string page = std::string{kPageWord} + std::to_string(paging_.back.size() + 1);
    (void)note.help.assign(page);
    return note;
}

Transition HdReaderPlan::on_tick() {
    TASTY_SEAT_BODY(HdReaderPlan);
    if (ask_owed_) {
        ask_(paging_.at);
        if (!ask_owed_)
            build_();
        return Transition{};
    }
    if (!out_.issued() || !ctx_.doc_reads)
        return Transition{};
    const std::optional<app::DocReadLane::Answer> answer = ctx_.doc_reads->take(
        out_,
        std::as_writable_bytes(std::span{page_})
    );
    if (!answer)
        return Transition{};
    out_ = app::DocReadLane::Ticket{};
    if (answer->fault) {
        fail_(answer->fault->code == Errc::not_found ? kNotOnCard : kUnreadable);
        return Transition{};
    }
    show_(infra::affine::first(std::string_view{page_}, answer->length), answer->ends);
    return Transition{};
}

void HdReaderPlan::ask_(proto::FileOffset from) {
    TASTY_SEAT_BODY(HdReaderPlan);
    showing_ = Showing::Loading;
    if (!ctx_.doc_reads) {
        refusals_.add();
        ask_owed_ = false;
        fail_(kNoLane);
        return;
    }
    const Ex<app::DocReadLane::Ticket> ticket = ctx_.doc_reads->ask(doc_.rel(), from);
    if (ticket) {
        out_ = *ticket;
        ask_owed_ = false;
        return;
    }
    ask_owed_ = ticket.error().code == Errc::would_block;
    if (!ask_owed_) {
        refusals_.add();
        fail_(kUnreadable);
    }
}

void HdReaderPlan::fail_(std::string_view why) {
    TASTY_SEAT_BODY(HdReaderPlan);
    showing_ = Showing::Fault;
    fault_ = why;
    lines_.clear();
    build_();
}

void HdReaderPlan::show_(std::string_view bytes, bool ends) {
    TASTY_SEAT_BODY(HdReaderPlan);
    DocText::Page page = DocText::lay_out_page(bytes, format_, ends, kLinesPerPage);
    paging_.ends = (ends && page.taken.size() == bytes.size()) || page.taken.empty();
    next_ = paging_.at + proto::FileSize::of(std::span{page.taken});
    lines_ = std::move(page.lines);
    showing_ = Showing::Lines;
    build_();
}

void HdReaderPlan::build_() {
    TASTY_SEAT_BODY(HdReaderPlan);
    rows_.clear();
    refs_.clear();
    if (!paging_.back.empty() && showing_ != Showing::Loading)
        rows_.push_back(std::make_unique<TurnRow>(*this, Turn::Previous));
    switch (showing_) {
        case Showing::Loading:
            rows_.push_back(std::make_unique<LineRow>(kLoading));
            break;
        case Showing::Fault:
            rows_.push_back(std::make_unique<LineRow>(fault_));
            break;
        case Showing::Lines:
            if (lines_.empty())
                rows_.push_back(std::make_unique<LineRow>(kEmpty));
            for (const DocText::Line& line : lines_) {
                if (line.kind == DocText::LineKind::Heading) {
                    rows_.push_back(std::make_unique<HdHeaderRow>(line.text));
                } else {
                    rows_.push_back(std::make_unique<LineRow>(line.text));
                }
            }
            if (!paging_.ends)
                rows_.push_back(std::make_unique<TurnRow>(*this, Turn::Next));
            break;
    }
    for (const std::unique_ptr<IRow>& row : rows_)
        refs_.emplace_back(*row);
}

Transition HdReaderPlan::turn_(Turn turn) {
    TASTY_SEAT_BODY(HdReaderPlan);
    if (!ctx_.launches.reader) {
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
    return ctx_.launches.reader->open(PageId::HdReader, doc_.at(to, std::move(back)), true);
}

Row HdReaderPlan::LineRow::describe(const RowCx&) const {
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

Row HdReaderPlan::TurnRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(TurnRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign(turn_ == Turn::Previous ? kPrevious : kNext);
    return r;
}

Transition HdReaderPlan::TurnRow::select(const RowCx&) {
    TASTY_SEAT_BODY(TurnRow);
    return plan_.turn_(turn_);
}

}
