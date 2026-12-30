// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/cheats_page.h"

#include <array>
#include <format>
#include <linux/input-event-codes.h>
#include <span>

#include "app/cheat_store.h"
#include "infra/ascii.h"
#include "infra/indexed_array.h"
#include "app/hd/page_description.h"
#include "ui/draw_classic.h"
#include "ui/key_decoder.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

static_assert(
    glyph_code(Glyph::CheatOn) == 26 && glyph_code(Glyph::CheatOff) == 27,
    "req: the enabled/disabled glyph pair"
);
static_assert(
    glyph_code(Glyph::ArrowUp) == 17 && glyph_code(Glyph::ArrowDown) == 16,
    "req: the first/last-row scroll arrows, shared with recents"
);
static_assert(
    glyph_code(Glyph::SubmenuArrow) == 0x16,
    "req / req: the truncation continuation glyph"
);

namespace {

constexpr std::string_view kGgSuffix = ".gg";

bool ends_with_gg(std::string_view s) noexcept {
    return infra::iends_with(s, kGgSuffix);
}

}

std::string cheat_row_text(const app::CheatRow& row) {
    std::string s;
    s.push_back(' ');
    s.push_back(glyph_char(row.enabled ? Glyph::CheatOn : Glyph::CheatOff));
    s.push_back(' ');
    s.append(row.name);

    if (s.size() > kGgSuffix.size() && ends_with_gg(s))
        s.resize(s.size() - kGgSuffix.size());
    if (s.size() > kClassicRowColumns) {
        s.resize(kClassicRowColumns);
        s.push_back(glyph_char(Glyph::SubmenuArrow));
    }
    return s;
}

std::string CheatsPage::title_text(const PageView& at) const {
    TASTY_SEAT_BODY(CheatsPage);
    return std::format("Cheats ({})", at.ctx.cheats.loaded().text().c_str());
}

CheatsPage::CheatsPage() noexcept : view_(rows_, ViewportPolicy{}) {}

bool CheatsPage::current_(const PageView& at) const noexcept {
    return at.ctx.cheats.opens() == opens_seen_;
}

RowSpan<const app::CheatRow> CheatsPage::live_rows_(const PageView& at) const {
    if (!current_(at))
        return {};
    return RowSpan<const app::CheatRow>{rows_};
}

std::optional<ScrollLine> CheatsPage::scroll_line_(const PageView& at) const {

    static constexpr std::array<char, 3> kOn{' ', glyph_char(Glyph::CheatOn), ' '};
    static constexpr std::array<char, 3> kOff{' ', glyph_char(Glyph::CheatOff), ' '};
    constexpr proto::OsdColCount kColumns{30};
    const RowIndex selected = view_.viewport().selected;
    const infra::OptRef<const app::CheatRow> found = live_rows_(at).find(selected);
    if (!found)
        return std::nullopt;
    const app::CheatRow& row = *found;
    std::string_view name = row.name;
    if (ends_with_gg(name))
        name.remove_suffix(kGgSuffix.size());
    const std::array<char, 3>& head = row.enabled ? kOn : kOff;
    const ScrollLine line{.head = {head.data(), head.size()}, .name = name, .max_len = kColumns};
    return scrolls(line) ? std::optional<ScrollLine>{line} : std::nullopt;
}

PageFacts CheatsPage::facts() const {
    TASTY_SEAT_BODY(CheatsPage);
    PageFacts f = Page::facts();
    f.wake_every_round = tree_ == OsdTree::Classic && name_moves_;
    return f;
}

void CheatsPage::refresh_(PageCall& at) {
    TASTY_SEAT_BODY(CheatsPage);
    rows_.clear();
    const std::size_t n = at.ctx.cheats.count();
    rows_.reserve(n);
    for (std::size_t i = 0; i < n; ++i)
        rows_.push_back(at.ctx.cheats.row(RowIndex::truncating(i)));
    view_.set_items(rows_);
    opens_seen_ = at.ctx.cheats.opens();
}

void CheatsPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(CheatsPage);
    tree_ = at.ctx.session.tree;
    redrawn_ = now_(at.view());
    refresh_(at);
    view_.set_policy(at.ctx.menu.viewport);
    view_.set_height(osd_height());

    if (at.menu.cheat_cursor.opens != opens_seen_)
        at.menu.cheat_cursor = CheatCursor{.opens = opens_seen_};
    view_.select(at.menu.cheat_cursor.row);
    name_moves_ = scroll_line_(at.view()).has_value();
}

void CheatsPage::on_facts(PageCall& at) {
    TASTY_SEAT_BODY(CheatsPage);
    undrawn_ = !current_(at.view());
    if (!undrawn_)
        return;
    refresh_(at);
    view_.home();
    at.menu.cheat_cursor = CheatCursor{.opens = opens_seen_};
    name_moves_ = scroll_line_(at.view()).has_value();
}

bool CheatsPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(CheatsPage);
    (void)out.page.title.assign(title_text(at));
    out.title_arrow = OsdRenderer::kArrowNone;

    const RowCount height = osd_height();
    const RowIndex first = view_.viewport().first;
    const RowIndex sel = view_.viewport().selected;
    const RowSpan<const app::CheatRow> cheat_rows = live_rows_(at);
    const RowCount count = cheat_rows.size();
    const RowIndex end = row_after(count);
    const app::hd::HdWindow win = out.window(sel, count);
    const RowRange window = rows(win.start, win.len);
    const RowRange viewport = rows(first, height);

    const auto classic_at = [&](RowCount r) {
        const RowIndex k = first + r;
        std::string s;
        std::optional<Glyph> leftchar;
        if (k < end) {
            s = cheat_row_text(cheat_rows[k]);
            if (r.empty() && k != RowIndex{})
                leftchar = Glyph::ArrowUp;
            if (r + kOneRow == height && k + kOneRow < end) {
                leftchar = Glyph::ArrowDown;
            }
        }
        return classic_row(
            osd_row_at(r),
            s,
            {.inverted = k < end && k == sel,
             .stippled = false,
             .leftchar = leftchar,
             .arrow = OsdRenderer::kArrowNone}
        );
    };

    if (sel < end && viewport.contains(sel)) {
        if (const auto line = scroll_line_(at))
            out.scrolled = scrolled_name(*line, osd_row_at(sel - first), now_(at) - redrawn_);
    }

    for (const RowIndex index : window) {
        PageRow r;
        r.has_hd = true;
        (void)r.hd.label.assign(cheat_rows[index].name);
        (void)r.hd.value.assign(cheat_rows[index].enabled ? "On" : "Off");
        r.hd.kind = app::hd::PageDescription::RowKind::Value;
        r.hd.steps = false;
        r.hd.enabled = true;
        r.hd.selected = index == sel;
        if (viewport.contains(index))
            r.classic = classic_at(index - first);
        if (!out.push(r))
            break;
    }
    for (const RowIndex v : rows(height)) {
        const RowCount r = v.before();
        if (first + r < end && window.contains(first + r))
            continue;
        PageRow row;
        row.classic = classic_at(r);
        if (!out.push(row))
            break;
    }
    return true;
}

void CheatsPage::publish_apply_(PageCall& at) {
    TASTY_SEAT_BODY(CheatsPage);

    if (!at.ctx.link_tx || !at.ctx.link_tx->push(proto::LinkOp::ApplyCheats{}))
        refusals_.add();
}

bool CheatsPage::navigate_(const UiEvent& ev) {
    TASTY_SEAT_BODY(CheatsPage);
    const auto pressed = [&](svc::EvdevCode key) {
        return KeyDecoder::is_make(ev.raw, key);
    };
    if (pressed(svc::EvdevCode{KEY_HOME})) {
        view_.home();
    } else if (pressed(svc::EvdevCode{KEY_END})) {
        view_.end();
    } else if (ev.buttons.intersects({UiEvent::Left}) || pressed(svc::EvdevCode{KEY_PAGEUP})) {
        view_.prev_page();
    } else if (ev.buttons.intersects({UiEvent::Right}) || pressed(svc::EvdevCode{KEY_PAGEDOWN})) {
        view_.next_page();
    } else if (ev.buttons.intersects({UiEvent::Down})) {
        view_.next();
    } else if (ev.buttons.intersects({UiEvent::Up})) {
        view_.prev();
    } else {
        return false;
    }
    return true;
}

Transition CheatsPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(CheatsPage);
    const Transition next = take_key_(ev, at);
    name_moves_ = scroll_line_(at.view()).has_value();
    return next;
}

Transition CheatsPage::take_key_(const UiEvent& ev, PageCall& at) {
    redrawn_ = now_(at.view());
    if (ev.buttons.intersects({UiEvent::Menu})) {

        return Transition::pop();
    }

    if (undrawn_ || !current_(at.view()))
        return Transition{};
    view_.set_height(osd_height());

    if (navigate_(ev)) {
        at.menu.cheat_cursor.row = view_.viewport().selected;
        return Transition{};
    }
    if (ev.buttons.intersects({UiEvent::Select})) {
        const RowIndex i = view_.viewport().selected;
        auto changed = at.ctx.cheats.toggle(i);
        if (!changed) {
            refusals_.add();
            return Transition{};
        }

        if (*changed) {
            publish_apply_(at);
        } else {
            refusals_.add();
        }
        infra::at_index(rows_, i) = at.ctx.cheats.row(i);
        return Transition{};
    }
    return Transition{};
}

os::RawMonotonicClock::time_point CheatsPage::now_(const PageView& at) const noexcept {
    return at.ctx.clock ? at.ctx.clock->now() : os::RawMonotonicClock::time_point{};
}

}
