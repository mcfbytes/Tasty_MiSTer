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

std::string CheatsPage::title_text() const {
    TASTY_SEAT_BODY(CheatsPage);
    return std::format("Cheats ({})", store_->loaded().text().c_str());
}

CheatsPage::CheatsPage(app::CheatStore& store, CheatCursor& cursor) noexcept
    : store_(&store),
      cursor_(cursor),
      view_(rows_, ViewportPolicy{}) {}

std::optional<ScrollLine> CheatsPage::scroll_line_() const {

    static constexpr std::array<char, 3> kOn{' ', glyph_char(Glyph::CheatOn), ' '};
    static constexpr std::array<char, 3> kOff{' ', glyph_char(Glyph::CheatOff), ' '};
    constexpr proto::OsdColCount kColumns{30};
    const RowIndex selected = view_.viewport().selected;

    if (store_->opens() != opens_seen_
        || !(selected < row_after(RowCount::truncating(rows_.size()))))
        return std::nullopt;
    const RowSpan<const app::CheatRow> rows{rows_};
    const app::CheatRow& row = rows[selected];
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
    f.wake_every_round = tree_ == OsdTree::Classic && scroll_line_().has_value();
    return f;
}

void CheatsPage::refresh_() {
    TASTY_SEAT_BODY(CheatsPage);
    rows_.clear();
    const std::size_t n = store_->count();
    rows_.reserve(n);
    for (std::size_t i = 0; i < n; ++i)
        rows_.push_back(store_->row(RowIndex::truncating(i)));
    view_.set_items(rows_);
    opens_seen_ = store_->opens();
}

void CheatsPage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(CheatsPage);
    link_tx_ = ctx.link_tx;
    clock_ = ctx.clock;
    tree_ = ctx.session.tree;
    redrawn_ = now_();
    refresh_();
    view_.set_policy(ctx.menu.viewport);
    view_.set_height(osd_height());

    if (cursor_.opens != opens_seen_)
        cursor_ = CheatCursor{.opens = opens_seen_};
    view_.select(cursor_.row);
}

Transition CheatsPage::on_tick(PageContext&) {
    TASTY_SEAT_BODY(CheatsPage);
    if (store_->opens() != opens_seen_ || rows_.size() != store_->count()) {
        refresh_();
        view_.home();
        cursor_ = CheatCursor{.opens = opens_seen_};
    }
    return Transition{};
}

bool CheatsPage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(CheatsPage);
    (void)out.page.title.assign(title_text());
    out.title_arrow = OsdRenderer::kArrowNone;

    const RowCount height = osd_height();
    const RowIndex first = view_.viewport().first;
    const RowIndex sel = view_.viewport().selected;
    const RowSpan<const app::CheatRow> cheat_rows{std::span<const app::CheatRow>{rows_}};
    const RowCount count = RowCount::truncating(rows_.size());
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
        if (const auto line = scroll_line_())
            out.scrolled = scrolled_name(*line, osd_row_at(sel - first), now_() - redrawn_);
    }

    for (const RowIndex at : window) {
        PageRow r;
        r.has_hd = true;
        (void)r.hd.label.assign(cheat_rows[at].name);
        (void)r.hd.value.assign(cheat_rows[at].enabled ? "On" : "Off");
        r.hd.kind = app::hd::PageDescription::RowKind::Value;
        r.hd.steps = false;
        r.hd.enabled = true;
        r.hd.selected = at == sel;
        if (viewport.contains(at))
            r.classic = classic_at(at - first);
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

void CheatsPage::publish_apply_() {
    TASTY_SEAT_BODY(CheatsPage);

    if (!link_tx_ || !link_tx_->push(proto::LinkOp::ApplyCheats{}))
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

Transition CheatsPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(CheatsPage);
    redrawn_ = now_();
    if (ev.buttons.intersects({UiEvent::Menu})) {

        return Transition::pop();
    }
    view_.set_height(osd_height());

    if (navigate_(ev)) {
        cursor_.row = view_.viewport().selected;
        return Transition{};
    }
    if (ev.buttons.intersects({UiEvent::Select})) {
        const RowIndex i = view_.viewport().selected;
        auto changed = store_->toggle(i);
        if (!changed) {
            refusals_.add();
            return Transition{};
        }

        if (*changed) {
            publish_apply_();
        } else {
            refusals_.add();
        }
        infra::at_index(rows_, i) = store_->row(i);
        return Transition{};
    }
    return Transition{};
}

}
