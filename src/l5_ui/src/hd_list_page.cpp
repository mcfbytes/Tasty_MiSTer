// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_list_page.h"

#include <algorithm>
#include <string>
#include <utility>

#include "app/hd/hd_window.h"
#include "app/hd/page_description.h"
#include "proto/types.h"
#include "ui/draw_classic.h"
#include "ui/hd_focus_memory.h"
#include "ui/hd_rewalk.h"
#include "ui/osd_renderer.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"
#include "infra/tally.h"

namespace mister::ui {

using RowKind = app::hd::PageDescription::RowKind;

HdListPage::HdListPage(std::unique_ptr<IHdPlan> plan, PageArg push_arg, const PageView& at)
    : plan_(std::move(plan)),
      push_arg_(push_arg) {
    TASTY_SEAT_BODY(HdListPage);
    std::optional<RowIndex> start = preferred_(at);
    if (!start && plan_->remembers_focus())
        start = recalled_(at);
    if (!start)
        start = first_focusable_from_(RowIndex{}, at);
    if (start)
        sel_ = *start;
}

PageId HdListPage::id() const {
    TASTY_SEAT_BODY(HdListPage);
    return plan_->id();
}

void HdListPage::on_exit(PageCall& at) noexcept {
    TASTY_SEAT_BODY(HdListPage);
    plan_->on_exit(at);
}

PageFacts HdListPage::facts() const {
    TASTY_SEAT_BODY(HdListPage);
    return plan_->facts();
}

HdListPage::PageRows HdListPage::page_rows_() const {
    const RowCount n = plan_->row_count();
    PageRows s{};
    s.pinned = std::min({plan_->pinned(), n, kMaxRows});
    const RowCount body = n - s.pinned;
    s.body = std::min(body, kMaxRows - s.pinned);
    s.dropped = body - s.body;
    return s;
}

RowIndex HdListPage::plan_row_(const PageRows& s, RowIndex page_row) const {
    return page_row < row_after(s.body)
        ? page_row
        : row_after(plan_->row_count() - s.pinned) + (page_row - row_after(s.body));
}

bool HdListPage::shown_(const PageRows& s, RowIndex page_row, const PageView& at) const {
    return page_row < s.end() && plan_->row_shown(plan_row_(s, page_row), at);
}

bool HdListPage::focusable_(RowIndex page_row, const PageView& at) const {
    const PageRows s = page_rows_();
    return shown_(s, page_row, at) && focusable(plan_->row_describe(plan_row_(s, page_row), at));
}

std::optional<RowIndex> HdListPage::first_focusable_from_(RowIndex from, const PageView& at) const {
    const PageRows s = page_rows_();
    const RowCount n = s.addressed();
    if (n.empty())
        return std::nullopt;
    RowIndex row = from;
    while (row >= s.end())
        row -= n;
    for (RowCount left = n; !left.empty(); left -= kOneRow) {
        if (focusable_(row, at))
            return row;
        row += kOneRow;
        if (row >= s.end())
            row = RowIndex{};
    }
    return std::nullopt;
}

std::optional<RowIndex> HdListPage::preferred_(const PageView& at) const {
    const std::optional<RowKey> want = plan_->preferred_focus(at);
    if (!want)
        return std::nullopt;
    const PageRows s = page_rows_();
    for (const RowIndex i : rows(s.addressed())) {
        if (focusable_(i, at) && plan_->row_key(plan_row_(s, i)) == want)
            return i;
    }
    return std::nullopt;
}

std::optional<RowIndex> HdListPage::recalled_(const PageView& at) const {
    const std::optional<HdFocusMemory::Focus> f = at.menu.hd_focus.recall(
        FocusKey::of(plan_->id(), push_arg_)
    );
    if (!f)
        return std::nullopt;
    const PageRows s = page_rows_();
    const RowCount n = s.addressed();
    if (f->key) {
        for (const RowIndex i : rows(n)) {
            if (focusable_(i, at) && plan_->row_key(plan_row_(s, i)) == f->key)
                return i;
        }
    }
    const RowIndex index = f->row;
    for (RowCount d{}; d <= std::max(index.before(), n); d += kOneRow) {
        if (index.before() >= d && focusable_(index - d, at))
            return index - d;
        if (focusable_(index + d, at))
            return index + d;
    }
    return std::nullopt;
}

HdListPage::Window HdListPage::window_(RowIndex prev_first, const PageView& at) const {
    const PageRows s = page_rows_();
    Window w{};
    RowSet<kMaxRows.size()> body{};
    RowIndex sel_at{};
    bool sel_in_body = false;
    for (const RowIndex i : rows(s.body)) {
        if (!shown_(s, i, at))
            continue;
        if (i == sel_) {
            sel_at = row_after(body.n);
            sel_in_body = true;
        }
        body.add(i);
    }
    RowSet<app::hd::PageDescription::kMaxRows> pinned{};
    for (const RowIndex i : rows(row_after(s.body), s.pinned)) {
        if (pinned.n >= RowCount::truncating(pinned.at.size()))
            break;
        if (shown_(s, i, at))
            pinned.add(i);
    }
    w.pinned = pinned.n;
    const RowCount height = RowCount::truncating(app::hd::PageDescription::kMaxRows) - w.pinned;

    const RowIndex selected = sel_in_body ? sel_at : prev_first;
    const app::hd::HdWindow bw = app::hd::hd_window(selected, body.n, prev_first, height);
    w.first = bw.start;
    w.total = body.n + w.pinned;
    for (const RowIndex k : rows(w.first, bw.len)) {
        w.page_row[row_after(w.count)] = body[k];
        w.count += kOneRow;
    }
    for (const RowIndex k : rows(w.pinned)) {
        w.page_row[row_after(w.count)] = pinned[k];
        w.count += kOneRow;
    }
    return w;
}

void HdListPage::focus_(RowIndex i, PageCall& at) {
    sel_ = i;
    if (!plan_->remembers_focus())
        return;
    const PageRows s = page_rows_();
    const std::optional<RowKey> key = i < s.end() ? plan_->row_key(plan_row_(s, i))
                                                  : std::optional<RowKey>{};
    at.menu.hd_focus.remember(FocusKey::of(plan_->id(), push_arg_), HdFocusMemory::Focus{i, key});
}

MenuMask HdListPage::mask(const PageView& at) const {
    TASTY_SEAT_BODY(HdListPage);
    MenuMask m{};
    const PageRows s = page_rows_();
    for (const RowIndex i : rows(s.addressed())) {
        if (focusable_(i, at))
            m = m.with(i);
    }
    return m;
}

void HdListPage::set_selection(RowIndex i, PageCall& at) {
    TASTY_SEAT_BODY(HdListPage);
    if (i != sel_)
        plan_->on_focus_moved(at);
    focus_(i, at);
}

RowIndex HdListPage::selection() const {
    TASTY_SEAT_BODY(HdListPage);
    return sel_;
}

std::optional<Page::TierRun> HdListPage::tier_run(RowIndex row, const PageView& at) const {
    TASTY_SEAT_BODY(HdListPage);
    const MenuMask m = mask(at);
    if (!m.contains(row))
        return std::nullopt;
    const PageRows s = page_rows_();
    const app::hd::RowTier tier = plan_->row_describe(plan_row_(s, row), at).tier;
    MenuMask run = row_bit(row);
    for (RowIndex i = row + kOneRow; i < row_after(kMaxRows); i += kOneRow) {
        if (!m.contains(i))
            continue;
        if (plan_->row_describe(plan_row_(s, i), at).tier != tier)
            break;
        run = run.with(i);
    }
    for (RowIndex i = row; i > RowIndex{};) {
        i -= kOneRow;
        if (!m.contains(i))
            continue;
        if (plan_->row_describe(plan_row_(s, i), at).tier != tier)
            break;
        run = run.with(i);
    }
    return TierRun{.tier = tier, .rows = run};
}

bool HdListPage::empty(const PageView& at) const {
    TASTY_SEAT_BODY(HdListPage);
    return !first_focusable_from_(RowIndex{}, at).has_value();
}

infra::Tally HdListPage::refusals() const noexcept {
    TASTY_SEAT_BODY(HdListPage);
    return refusals_.sum(plan_->refusals());
}

ConnectDemand HdListPage::connect_demand() const {
    TASTY_SEAT_BODY(HdListPage);
    return plan_->connect_demand();
}

app::StatusDemand HdListPage::status_demand() const {
    TASTY_SEAT_BODY(HdListPage);
    return plan_->status_demand();
}

Transition HdListPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(HdListPage);
    return plan_->on_tick(at);
}

bool HdListPage::holds_live_script() const {
    TASTY_SEAT_BODY(HdListPage);
    return plan_->holds_pairing();
}

bool HdListPage::bt_pairing_active() const {
    TASTY_SEAT_BODY(HdListPage);
    return plan_->holds_pairing();
}

bool HdListPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(HdListPage);
    const Window w = window_(out.page.first, at);
    const PageRows s = page_rows_();
    (void)out.page.title.assign(plan_->title());
    out.title_arrow = OsdRenderer::kArrowNone;
    out.page.first = w.first;
    out.page.total = w.total;
    out.page.pinned = w.pinned;
    out.page.hub_icons = plan_->hub_icons();

    for (const RowIndex k : rows(w.count)) {
        PageRow r;
        r.has_hd = true;
        app::hd::PageDescription::Row d = plan_->row_describe(plan_row_(s, w.page_row[k]), at);
        d.selected = focusable(d) && w.page_row[k] == sel_;
        r.hd = d;
        if (!out.push(r))
            break;
    }

    const Window c = window_(RowIndex{}, at);
    for (const RowIndex line : rows(c.count)) {
        const RowIndex page_row = c.page_row[line];
        const app::hd::PageDescription::Row d = plan_->row_describe(plan_row_(s, page_row), at);
        std::string text(d.label.view());
        if (d.kind == RowKind::Value && !d.value.empty())
            text.append("  ").append(d.value.view());
        if (d.kind == RowKind::Submenu)
            text.append(" >");
        const bool inverted = focusable(d) && page_row == sel_;
        PageRow r;
        r.classic = classic_row(
            osd_row_at(line.before()),
            text,
            {.inverted = inverted, .arrow = OsdRenderer::kArrowNone}
        );
        if (!out.push(r))
            break;
    }

    (void)describe_hub(out.page, at);
    if (focusable_(sel_, at)) {
        const Footnote note = plan_->row_footnote(plan_row_(s, sel_), at);
        out.page.help = note.help;
        out.page.key_line = note.key_line;
        out.page.banner = note.banner;
    }
    return true;
}

bool HdListPage::describe_hub(app::hd::PageDescription& out, const PageView& at) const {
    TASTY_SEAT_BODY(HdListPage);
    out.hub = {};
    if (!plan_->hub() && !plan_->rail())
        return false;
    const PageRows s = page_rows_();
    for (const RowIndex i : rows(s.addressed())) {
        if (out.hub.count.full_in(out.hub.items))
            break;
        if (!focusable_(i, at))
            continue;
        const app::hd::PageDescription::Row d = plan_->row_describe(plan_row_(s, i), at);
        app::hd::PageDescription::Hub::Item& item = out.hub.count.slot_after(out.hub.items);
        (void)item.label.assign(d.label.view());
        item.icon = d.icon;
        item.enabled = d.enabled;
        if (i == sel_)
            out.hub.open = row_after(out.hub.count);
        out.hub.count += kOneRow;
    }
    return !out.hub.count.empty();
}

std::optional<Transition> HdListPage::on_answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdListPage);
    if (const std::optional<Transition> said = plan_->row_answer(answer, at))
        return said;
    return plan_->answer(answer, at);
}

AskId HdListPage::held_ask() const noexcept {
    TASTY_SEAT_BODY(HdListPage);
    return plan_->held_ask();
}

void HdListPage::hold_ask(AskId ask) noexcept {
    TASTY_SEAT_BODY(HdListPage);
    plan_->hold_ask(ask);
}

Transition HdListPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(HdListPage);
    if (ev.buttons.intersects({UiEvent::Menu}))
        return Transition::close_all();
    if (ev.buttons.intersects({UiEvent::Back}))
        return Transition::leave();
    const bool select = ev.buttons.intersects({UiEvent::Select});
    const bool step = ev.buttons.intersects({UiEvent::Plus | UiEvent::Minus});
    if (!select && !step)
        return Transition{};
    if (!focusable_(sel_, at.view())) {
        if (select)
            refusals_.add();
        return Transition{};
    }
    const RowIndex row = plan_row_(page_rows_(), sel_);
    if (select)
        return plan_->row_select(row, at);
    if (!plan_->row_describe(row, at.view()).steps)
        return Transition{};
    return plan_->row_step(
        row,
        ev.buttons.intersects({UiEvent::Plus}) ? CycleDir::Next : CycleDir::Back,
        at
    );
}

void HdListPage::refocus_(PageCall& at) {
    if (focusable_(sel_, at.view()))
        return;
    if (const std::optional<RowIndex> next = first_focusable_from_(sel_ + kOneRow, at.view())) {
        focus_(*next, at);
    }
}

void HdListPage::on_facts(PageCall& at) {
    TASTY_SEAT_BODY(HdListPage);
    plan_->refresh(at);
    refocus_(at);
}

infra::OptRef<IMaskRebuild> HdListPage::mask_rebuild() {
    TASTY_SEAT_BODY(HdListPage);
    if (!plan_->rewalker())
        return {};
    return infra::OptRef<IMaskRebuild>{static_cast<IMaskRebuild&>(*this)};
}

void HdListPage::rebuild(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) {
    TASTY_SEAT_BODY(HdListPage);
    if (const infra::OptRef<IHdRewalk> r = plan_->rewalker())
        r->rewalk(table, env, at);
    refocus_(at);
}

proto::SubmenuNo HdListPage::page() const noexcept {
    TASTY_SEAT_BODY(HdListPage);
    return proto::kRootSubmenu;
}

}
