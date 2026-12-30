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
    return Row::of(kind, label);
}

}

HdCheatsPlan::HdCheatsPlan(const HdPlanInputs& in) {
    TASTY_SEAT_BODY(HdCheatsPlan);
    rebuild_(in.at);
}

void HdCheatsPlan::after_row(PageCall& at) {
    TASTY_SEAT_BODY(HdCheatsPlan);
    if (state_.relist_)
        rebuild_(at);
}

PageId HdCheatsPlan::id() const {
    TASTY_SEAT_BODY(HdCheatsPlan);
    return PageId::HdCheats;
}

std::string_view HdCheatsPlan::title() const {
    TASTY_SEAT_BODY(HdCheatsPlan);
    return state_.title_;
}

RowCount HdCheatsPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdCheatsPlan);
    return kOneRow;
}

Footnote HdCheatsPlan::row_footnote(RowIndex, const PageView&) const {
    TASTY_SEAT_BODY(HdCheatsPlan);
    Footnote f{};
    if (!state_.none_)
        (void)f.help.assign("Left, Right or Select turns a code on or off.");
    return f;
}

infra::Tally HdCheatsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdCheatsPlan);
    return state_.refusals_;
}

void HdCheatsPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdCheatsPlan);
    state_.undrawn_ = at.ctx.cheats.opens() != state_.opens_seen_;
    if (state_.undrawn_)
        list_from_first_(at);
}

Transition HdCheatsPlan::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(HdCheatsPlan);
    if (state_.filter_moved_)
        list_from_first_(at);
    return Transition{};
}

void HdCheatsPlan::list_from_first_(PageCall& at) {
    state_.first_ = RowIndex{};
    rebuild_(at);
}

void HdCheatsPlan::rebuild_(PageCall& at) {
    list_.clear();
    state_.relist_ = false;
    state_.matches_.clear();
    state_.filter_moved_ = false;
    state_.total_ = RowCount::truncating(at.ctx.cheats.count());
    state_.none_ = state_.total_.empty();
    state_.opens_seen_ = at.ctx.cheats.opens();

    state_.enabled_ = RowCount{};
    for (const RowIndex i : ui::rows(state_.total_)) {
        const app::CheatRow code = at.ctx.cheats.row(i);
        if (code.enabled)
            state_.enabled_ += kOneRow;
        if (state_.filter_.empty() || infra::icontains(code_name(code.name), state_.filter_.view()))
            state_.matches_.push_back(i);
    }
    state_.shown_ = RowCount::truncating(state_.matches_.size());
    state_.no_match_ = !state_.none_ && state_.shown_.empty();
    if (state_.first_.before() >= state_.shown_)
        state_.first_ = RowIndex{};
    state_.recount_();
    state_.title_.assign(kTitle);
    if (!at.ctx.cheats.archive().empty()) {
        state_.title_.append(": ").append(infra::basename(at.ctx.cheats.archive()));
    }

    const RowCount len = std::min(
        HdCheatsState::kCodesPerPage,
        state_.shown_ - state_.first_.before()
    );
    const RowSpan<const RowIndex> kept{std::span<const RowIndex>{state_.matches_}};
    list_.add(std::make_unique<HdCheatsState::CountRow>());
    list_.add(std::make_unique<HdCheatsState::FindRow>());
    list_.add(std::make_unique<HdCheatsState::ClearFindRow>());
    list_
        .add(
            std::make_unique<HdValueRow>(HdValueRow::Spec{.label = "No cheats loaded", .value = {}})
        )
        .gate = HdCheatsState::Gate::Empty;
    list_
        .add(
            std::make_unique<HdValueRow>(HdValueRow::Spec{.label = "No code matches", .value = {}})
        )
        .gate = HdCheatsState::Gate::NoMatch;
    list_.add(std::make_unique<HdCheatsState::TurnRow>(false));
    for (const RowIndex i : ui::rows(state_.first_, len))
        list_.add(std::make_unique<HdCheatsState::CodeRow>(kept[i]));
    list_.add(std::make_unique<HdCheatsState::TurnRow>(true));
    list_.add(std::make_unique<HdCheatsState::AllOffRow>());
}

void HdCheatsState::recount_() {
    count_text_ = std::format("{} of {} on", enabled_.text().view(), total_.text().view());
    if (!filter_.empty())
        count_text_ += std::format(", {} shown", shown_.text().view());
}

void HdCheatsState::apply_find_(std::string_view text) {
    (void)filter_.assign(text);
    filter_moved_ = true;
}

bool HdCheatsState::more_() const noexcept {
    return first_.before() + kCodesPerPage < shown_;
}

void HdCheatsState::turn_(bool forward) {
    if (forward) {
        if (!more_())
            return;
        first_ += kCodesPerPage;
    } else {
        first_ = first_.before() > kCodesPerPage ? first_ - kCodesPerPage : RowIndex{};
    }
    relist_ = true;
}

void HdCheatsState::publish_apply_(PageCall& at) {
    if (!at.ctx.link_tx || !at.ctx.link_tx->push(proto::LinkOp::ApplyCheats{}))
        refusals_.add();
}

bool HdCheatsState::drawn_(const PageCall& at) const noexcept {
    return !undrawn_ && at.ctx.cheats.opens() == opens_seen_;
}

void HdCheatsState::toggle_(RowIndex index, PageCall& at) {
    if (!drawn_(at))
        return;
    const auto changed = at.ctx.cheats.toggle(index);
    if (!changed || !*changed) {
        refusals_.add();
        return;
    }
    publish_apply_(at);
    const bool on = at.ctx.cheats.row(index).enabled;
    enabled_ = on ? enabled_ + kOneRow : enabled_ - kOneRow;
    recount_();
}

void HdCheatsState::all_off_(PageCall& at) {
    if (!drawn_(at))
        return;
    bool any = false;
    for (const RowIndex i : ui::rows(total_)) {
        if (!at.ctx.cheats.row(i).enabled)
            continue;
        const auto changed = at.ctx.cheats.toggle(i);
        if (changed && *changed) {
            any = true;
        } else {
            refusals_.add();
        }
    }
    if (any)
        publish_apply_(at);
    relist_ = true;
}

bool HdCheatsState::CountRow::shown(const HdCheatsState& s, const RowView&) const {
    TASTY_SEAT_BODY(CountRow);
    return !s.none_;
}

Row HdCheatsState::CountRow::describe(const HdCheatsState& s, const RowView&) const {
    TASTY_SEAT_BODY(CountRow);
    return plain_row(RowKind::Header, s.count_text_);
}

Transition HdCheatsState::CountRow::select(HdCheatsState&, const RowCx&) {
    TASTY_SEAT_BODY(CountRow);
    return Transition{};
}

Row HdCheatsState::CodeRow::describe(const HdCheatsState&, const RowView& cx) const {
    TASTY_SEAT_BODY(CodeRow);
    const app::CheatRow code = cx.at.ctx.cheats.row(at_);
    Row r = plain_row(RowKind::Value, code_name(code.name));
    (void)r.value.assign(code.enabled ? "On" : "Off");
    r.steps = true;
    return r;
}

Transition HdCheatsState::CodeRow::select(HdCheatsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(CodeRow);
    s.toggle_(at_, cx.at);
    return Transition{};
}

Transition HdCheatsState::CodeRow::step(HdCheatsState& s, CycleDir, const RowCx& cx) {
    TASTY_SEAT_BODY(CodeRow);
    return select(s, cx);
}

bool HdCheatsState::FindRow::shown(const HdCheatsState& s, const RowView&) const {
    TASTY_SEAT_BODY(FindRow);
    return !s.none_;
}

Row HdCheatsState::FindRow::describe(const HdCheatsState& s, const RowView&) const {
    TASTY_SEAT_BODY(FindRow);
    Row r = plain_row(RowKind::Action, "Find a code");
    r.icon = app::hd::IconId::Search;
    (void)r.value.assign(s.filter_.view());
    return r;
}

Transition HdCheatsState::FindRow::select(HdCheatsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(FindRow);
    if (!cx.at.ctx.launches.entry) {
        s.refusals_.add();
        return Transition{};
    }
    s.find_ticket_ = cx.at.ctx.launches.entry->mint();
    const TextEntryRequest ask{
        .kind = TextEntryKind::Search,
        .title = std::string{kFindTitle},
        .initial = std::string{s.filter_.view()},
        .ask = s.find_ticket_
    };
    return cx.at.ctx.launches.entry->open(PageId::TextEntry, ask);
}

bool HdCheatsState::ClearFindRow::shown(const HdCheatsState& s, const RowView&) const {
    TASTY_SEAT_BODY(ClearFindRow);
    return !s.filter_.empty();
}

Row HdCheatsState::ClearFindRow::describe(const HdCheatsState&, const RowView&) const {
    TASTY_SEAT_BODY(ClearFindRow);
    return plain_row(RowKind::Action, "Show every code");
}

Transition HdCheatsState::ClearFindRow::select(HdCheatsState& s, const RowCx&) {
    TASTY_SEAT_BODY(ClearFindRow);
    s.apply_find_({});
    s.first_ = RowIndex{};
    s.relist_ = true;
    return Transition{};
}

bool HdCheatsState::TurnRow::shown(const HdCheatsState& s, const RowView&) const {
    TASTY_SEAT_BODY(TurnRow);
    return forward_ ? s.more_() : s.first_ != RowIndex{};
}

Row HdCheatsState::TurnRow::describe(const HdCheatsState&, const RowView&) const {
    TASTY_SEAT_BODY(TurnRow);
    return plain_row(RowKind::Action, forward_ ? "More codes" : "Previous codes");
}

Transition HdCheatsState::TurnRow::select(HdCheatsState& s, const RowCx&) {
    TASTY_SEAT_BODY(TurnRow);
    s.turn_(forward_);
    return Transition{};
}

bool HdCheatsState::AllOffRow::shown(const HdCheatsState& s, const RowView&) const {
    TASTY_SEAT_BODY(AllOffRow);
    return !s.none_;
}

Row HdCheatsState::AllOffRow::describe(const HdCheatsState& s, const RowView&) const {
    TASTY_SEAT_BODY(AllOffRow);
    Row r = plain_row(RowKind::Action, "All off");
    r.enabled = !s.enabled_.empty();
    return r;
}

Transition HdCheatsState::AllOffRow::select(HdCheatsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(AllOffRow);
    if (!s.enabled_.empty())
        s.all_off_(cx.at);
    return Transition{};
}

std::optional<Transition> HdCheatsPlan::answer(const PopupAnswer& answer, PageCall&) {
    TASTY_SEAT_BODY(HdCheatsPlan);
    const auto typed = answer.answering<TextAnswer>(state_.find_ticket_);
    if (!typed)
        return std::nullopt;
    if (typed->entered) {
        if (const auto text = infra::as<TextEntryResult::Search>(*typed->entered))
            state_.apply_find_(text->text.view());
    }
    return Transition::pop();
}

}
