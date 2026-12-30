// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ini_list_page.h"

#include <linux/input-event-codes.h>

#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "app/hd/page_description.h"
#include "app/ui_request.h"
#include "ui/draw_classic.h"
#include "ui/key_decoder.h"
#include "ui/osd_renderer.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr std::string_view kTitle = "Config";
constexpr std::string_view kActive = "Active";

}

void IniListPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(IniListPage);
    const app::IniCell::Sample s = at.ctx.ini.sample();
    if (s)
        catalog_ = s.value;

    std::size_t n = 0;
    std::size_t active = 0;
    for (std::size_t slot = 0; slot < slots_.size(); ++slot) {
        const svc::IniChoice c = svc::ini_choice_at(slot);
        if (c != svc::IniChoice::Main && !catalog_.has(c))
            continue;
        if (c == catalog_.active)
            active = n;
        slots_[n++] = c;
    }
    view_.set_items(std::span<const svc::IniChoice>{slots_}.first(n));
    view_.set_height(osd_height());
    view_.select(RowIndex::truncating(active));
}

PageFacts IniListPage::facts() const {
    TASTY_SEAT_BODY(IniListPage);
    PageFacts f = kDefaultPageFacts;
    f.osd_rows = kFullOsdRows;
    return f;
}

bool IniListPage::walk(PageWalk& out, const PageView&) const {
    TASTY_SEAT_BODY(IniListPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowNone;

    const RowCount height = osd_height();
    const RowIndex first = view_.viewport().first;
    const RowIndex sel = view_.viewport().selected;
    const RowCount count = view_.count();
    const RowIndex end = row_after(count);
    const RowSpan<const svc::IniChoice> listed{
        std::span<const svc::IniChoice>{slots_}.first(count.size())
    };
    const app::hd::HdWindow win = out.window(sel, count);
    const RowRange window = rows(win.start, win.len);
    const RowRange viewport = rows(first, height);

    const auto classic_at = [&](RowCount r) {
        const RowIndex k = first + r;
        std::string s;
        std::optional<Glyph> leftchar;
        if (k < end) {
            s = " ";
            s += catalog_.index.display_name(listed[k]);
            if (s.size() > kClassicRowColumns)
                s.resize(kClassicRowColumns);
            if (r.empty() && k != RowIndex{})
                leftchar = Glyph::ArrowUp;
            if (r + kOneRow == height && k + kOneRow < end)
                leftchar = Glyph::ArrowDown;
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

    for (const RowIndex row_no : window) {
        PageRow row;
        row.has_hd = true;
        (void)row.hd.label.assign(catalog_.index.display_name(listed[row_no]));
        if (listed[row_no] == catalog_.active)
            (void)row.hd.value.assign(kActive);
        row.hd.kind = app::hd::PageDescription::RowKind::Value;
        row.hd.selected = row_no == sel;
        if (viewport.contains(row_no))
            row.classic = classic_at(row_no - first);
        if (!out.push(row))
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

bool IniListPage::navigate_(const UiEvent& ev) {
    TASTY_SEAT_BODY(IniListPage);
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

void IniListPage::choose_(PageCall& at) {
    TASTY_SEAT_BODY(IniListPage);
    const infra::OptRef<const svc::IniChoice> chosen = view_.selected();
    if (chosen && !push_ask(at.ctx.ui_requests, app::UiRequest::SwitchIni{.ini = *chosen}))
        refusals_.add();
}

Transition IniListPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(IniListPage);
    if (ev.buttons.intersects({UiEvent::Menu}))
        return Transition::pop();
    view_.set_height(osd_height());
    if (navigate_(ev))
        return Transition{};
    if (ev.buttons.intersects({UiEvent::Select}))
        choose_(at);
    return Transition{};
}

}
