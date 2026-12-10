// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_cheats_plan.h"

#include <algorithm>
#include <format>

#include "app/cheat_store.h"
#include "infra/ascii.h"
#include "infra/message_sum.h"
#include "infra/path_parts.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "ui/text_entry_launch.h"
#include "ui/text_entry_request.h"
#include "ui/text_entry_result.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kGgSuffix = ".gg";
constexpr std::string_view kTitle = "Cheats";
constexpr std::string_view kFindTitle = "Find a cheat";

std::string_view code_name(std::string_view name) noexcept {
    if (name.size() > kGgSuffix.size() && infra::iends_with(name, kGgSuffix))
        name.remove_suffix(kGgSuffix.size());
    return name;
}

Row plain_row(RowKind kind, std::string_view label) {
    Row r{};
    r.kind = kind;
    (void)r.label.assign(label);
    return r;
}

}

HdCheatsPlan::HdCheatsPlan(const HdPlanInputs& in) : ctx_(in.ctx), store_(in.ctx.cheats) {
    TASTY_SEAT_BODY(HdCheatsPlan);
    rebuild_();
}

PageId HdCheatsPlan::id() const {
    TASTY_SEAT_BODY(HdCheatsPlan);
    return PageId::HdCheats;
}

std::string_view HdCheatsPlan::title() const {
    TASTY_SEAT_BODY(HdCheatsPlan);
    return title_;
}

std::span<const std::reference_wrapper<IRow>> HdCheatsPlan::rows() const {
    TASTY_SEAT_BODY(HdCheatsPlan);
    return refs_;
}

RowCount HdCheatsPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdCheatsPlan);
    return kOneRow;
}

Footnote HdCheatsPlan::footnote(const IRow&) const {
    TASTY_SEAT_BODY(HdCheatsPlan);
    Footnote f{};
    if (!none_)
        (void)f.help.assign("Left, Right or Select turns a code on or off.");
    return f;
}

infra::Tally HdCheatsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdCheatsPlan);
    return refusals_;
}

infra::Tally HdCheatsPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdCheatsPlan);
    return published_;
}

Transition HdCheatsPlan::on_tick() {
    TASTY_SEAT_BODY(HdCheatsPlan);
    const bool store_moved = store_
        && (store_->opens() != opens_seen_ || RowCount::truncating(store_->count()) != total_);
    if (store_moved || filter_moved_) {
        first_ = RowIndex{};
        rebuild_();
    }
    return Transition{};
}

void HdCheatsPlan::rebuild_() {
    codes_.clear();
    refs_.clear();
    matches_.clear();
    filter_moved_ = false;
    total_ = store_ ? RowCount::truncating(store_->count()) : RowCount{};
    none_ = total_.empty();
    opens_seen_ = store_ ? store_->opens() : svc::Generation{};

    enabled_ = RowCount{};
    for (const RowIndex i : ui::rows(total_)) {
        const app::CheatRow code = store_->row(i);
        if (code.enabled)
            enabled_ += kOneRow;
        if (filter_.empty() || infra::icontains(code_name(code.name), filter_.view()))
            matches_.push_back(i);
    }
    shown_ = RowCount::truncating(matches_.size());
    no_match_ = !none_ && shown_.empty();
    if (first_.before() >= shown_)
        first_ = RowIndex{};
    recount_();
    title_.assign(kTitle);
    if (store_ && !store_->archive().empty()) {
        title_.append(": ").append(infra::basename(store_->archive()));
    }

    const RowCount len = std::min(kCodesPerPage, shown_ - first_.before());
    const RowSpan<const RowIndex> kept{std::span<const RowIndex>{matches_}};
    for (const RowIndex i : ui::rows(first_, len))
        codes_.emplace_back(*this, kept[i]);

    refs_.emplace_back(count_row_);
    refs_.emplace_back(find_row_);
    refs_.emplace_back(clear_row_);
    refs_.emplace_back(empty_gate_);
    refs_.emplace_back(no_match_gate_);
    refs_.emplace_back(prev_row_);
    for (CodeRow& c : codes_)
        refs_.emplace_back(c);
    refs_.emplace_back(more_row_);
    refs_.emplace_back(all_off_row_);
}

void HdCheatsPlan::recount_() {
    count_text_ = std::format("{} of {} on", enabled_.text().view(), total_.text().view());
    if (!filter_.empty())
        count_text_ += std::format(", {} shown", shown_.text().view());
}

void HdCheatsPlan::apply_find_(std::string_view text) {
    (void)filter_.assign(text);
    filter_moved_ = true;
}

bool HdCheatsPlan::more_() const noexcept {
    return first_.before() + kCodesPerPage < shown_;
}

void HdCheatsPlan::turn_(bool forward) {
    if (forward) {
        if (!more_())
            return;
        first_ += kCodesPerPage;
    } else {
        first_ = first_.before() > kCodesPerPage ? first_ - kCodesPerPage : RowIndex{};
    }
    rebuild_();
}

void HdCheatsPlan::publish_apply_() {
    if (!ctx_.link_tx || !ctx_.link_tx->push(proto::LinkOp::ApplyCheats{})) {
        refusals_.add();
        return;
    }
    published_.add();
}

void HdCheatsPlan::toggle_(RowIndex at) {
    if (!store_) {
        refusals_.add();
        return;
    }
    const auto changed = store_->toggle(at);
    if (!changed || !*changed) {
        refusals_.add();
        return;
    }
    publish_apply_();
    const bool on = store_->row(at).enabled;
    enabled_ = on ? enabled_ + kOneRow : enabled_ - kOneRow;
    recount_();
}

void HdCheatsPlan::all_off_() {
    if (!store_) {
        refusals_.add();
        return;
    }
    bool any = false;
    for (const RowIndex i : ui::rows(total_)) {
        if (!store_->row(i).enabled)
            continue;
        const auto changed = store_->toggle(i);
        if (changed && *changed) {
            any = true;
        } else {
            refusals_.add();
        }
    }
    if (any)
        publish_apply_();
    rebuild_();
}

bool HdCheatsPlan::CountRow::shown() const {
    TASTY_SEAT_BODY(CountRow);
    return !plan_.none_;
}

Row HdCheatsPlan::CountRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(CountRow);
    return plain_row(RowKind::Header, plan_.count_text_);
}

Transition HdCheatsPlan::CountRow::select(const RowCx&) {
    TASTY_SEAT_BODY(CountRow);
    return Transition{};
}

Row HdCheatsPlan::CodeRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(CodeRow);
    const app::CheatRow code = plan_.store_->row(at_);
    Row r = plain_row(RowKind::Value, code_name(code.name));
    (void)r.value.assign(code.enabled ? "On" : "Off");
    r.steps = true;
    return r;
}

Transition HdCheatsPlan::CodeRow::select(const RowCx&) {
    TASTY_SEAT_BODY(CodeRow);
    plan_.toggle_(at_);
    return Transition{};
}

Transition HdCheatsPlan::CodeRow::step(CycleDir, const RowCx& cx) {
    TASTY_SEAT_BODY(CodeRow);
    return select(cx);
}

bool HdCheatsPlan::FindRow::shown() const {
    TASTY_SEAT_BODY(FindRow);
    return !plan_.none_;
}

Row HdCheatsPlan::FindRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(FindRow);
    Row r = plain_row(RowKind::Action, "Find a code");
    r.icon = app::hd::IconId::Search;
    (void)r.value.assign(plan_.filter_.view());
    return r;
}

Transition HdCheatsPlan::FindRow::select(const RowCx&) {
    TASTY_SEAT_BODY(FindRow);
    if (!plan_.ctx_.launches.entry) {
        plan_.refusals_.add();
        return Transition{};
    }
    const TextEntryRequest ask{
        .kind = TextEntryKind::Search,
        .title = kFindTitle,
        .initial = plan_.filter_.view(),
        .host = infra::OptRef<ITextEntryHost>{plan_.find_host_}
    };
    return plan_.ctx_.launches.entry->open(PageId::TextEntry, ask);
}

bool HdCheatsPlan::ClearFindRow::shown() const {
    TASTY_SEAT_BODY(ClearFindRow);
    return !plan_.filter_.empty();
}

Row HdCheatsPlan::ClearFindRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ClearFindRow);
    return plain_row(RowKind::Action, "Show every code");
}

Transition HdCheatsPlan::ClearFindRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ClearFindRow);
    plan_.apply_find_({});
    plan_.first_ = RowIndex{};
    plan_.rebuild_();
    return Transition{};
}

Transition HdCheatsPlan::FindHost::on_entered(const TextEntryResult& result) {
    TASTY_SEAT_BODY(FindHost);
    if (const auto typed = infra::as<TextEntryResult::Search>(result)) {
        plan_.apply_find_(typed->text.view());
    }
    return Transition::pop();
}

bool HdCheatsPlan::TurnRow::shown() const {
    TASTY_SEAT_BODY(TurnRow);
    return forward_ ? plan_.more_() : plan_.first_ != RowIndex{};
}

Row HdCheatsPlan::TurnRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(TurnRow);
    return plain_row(RowKind::Action, forward_ ? "More codes" : "Previous codes");
}

Transition HdCheatsPlan::TurnRow::select(const RowCx&) {
    TASTY_SEAT_BODY(TurnRow);
    plan_.turn_(forward_);
    return Transition{};
}

bool HdCheatsPlan::AllOffRow::shown() const {
    TASTY_SEAT_BODY(AllOffRow);
    return !plan_.none_;
}

Row HdCheatsPlan::AllOffRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(AllOffRow);
    Row r = plain_row(RowKind::Action, "All off");
    r.enabled = !plan_.enabled_.empty();
    return r;
}

Transition HdCheatsPlan::AllOffRow::select(const RowCx&) {
    TASTY_SEAT_BODY(AllOffRow);
    if (!plan_.enabled_.empty())
        plan_.all_off_();
    return Transition{};
}

}
