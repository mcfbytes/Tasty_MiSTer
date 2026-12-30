// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/classic_options_view.h"

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "app/hd/page_description.h"
#include "ui/draw_classic.h"
#include "ui/options_model.h"
#include "ui/options_keys.h"
#include "ui/option_item.h"
#include "ui/options_surface.h"
#include "ui/osd_renderer.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

PageId ClassicOptionsView::id() const {
    TASTY_SEAT_BODY(ClassicOptionsView);
    return PageId::CoreOptions;
}

BuildEnv ClassicOptionsView::walk_env(const BuildEnv& env) const {
    TASTY_SEAT_BODY(ClassicOptionsView);
    return env;
}

void ClassicOptionsView::on_model_rebuilt(IOptionsSurface& desk, PageCall&) {
    TASTY_SEAT_BODY(ClassicOptionsView);
    track_viewport(desk.model());
}

proto::FieldValue ClassicOptionsView::status_field(
    proto::BitField b,
    const IOptionsSurface& desk,
    const PageView& at
) {
    return desk.field(b, at);
}

std::string ClassicOptionsView::compose(
    const OptionItem& it,
    const IOptionsSurface& desk,
    const PageView& at
) {
    const std::string held = desk.held_name(it, at);
    return it.compose(
        OptionItem::Look{
            .flat = desk.model().flat(),
            .value = status_field(it.bits, desk, at),
            .held = held
        }
    );
}

std::optional<Glyph> ClassicOptionsView::leftchar_of(OsdRow row, bool has_ring) const noexcept {
    if (row == proto::OsdRow{} && first_row_ != RowIndex{})
        return Glyph::ArrowUp;
    if (row == last_osd_row(osd_height()) && !has_ring)
        return Glyph::ArrowDown;
    return std::nullopt;
}

template <class Visit>
void ClassicOptionsView::for_each_drawn(const OptionsModel& model, Visit&& visit) {
    for (const std::unique_ptr<OptionItem>& owned : model.items()) {
        if (owned->drawn_row.has_value())
            visit(*owned);
    }
}

ClassicOptionsView::DrawnList ClassicOptionsView::compose_drawn(
    const IOptionsSurface& desk,
    const PageView& at
) const {
    DrawnList list{};
    const bool flat = desk.model().flat();
    for_each_drawn(desk.model(), [&](const OptionItem& it) {
        const OptionItem::Look look{.flat = flat, .value = status_field(it.bits, desk, at)};
        const std::optional<app::hd::PageDescription::Row> own = it.describe(look);

        if (!own)
            return;
        app::hd::PageDescription::Row row = *own;

        if (it.selectable_index.has_value() && *it.selectable_index == sel_) {
            row.selected = true;
            list.selected = RowIndex::truncating(list.rows.size());
        }
        list.rows.push_back(Drawn{.hd = row, .item = infra::OptRef<const OptionItem>{it}});
    });
    return list;
}

void ClassicOptionsView::compose_lines(
    RowSpan<Line> lines,
    const IOptionsSurface& desk,
    const PageView& at
) const {
    const RowCount rows = osd_height();
    for_each_drawn(desk.model(), [&](const OptionItem& it) {
        const RowIndex placed = *it.drawn_row;
        if (placed < first_row_)
            return;
        const RowCount row = placed - first_row_;
        if (row >= rows)
            return;
        lines[row_after(row)].text = compose(it, desk, at);
    });
}

bool ClassicOptionsView::walk(
    PageWalk& out,
    const IOptionsSurface& desk,
    const PageView& at
) const {
    TASTY_SEAT_BODY(ClassicOptionsView);
    const OptionsModel& model = desk.model();
    (void)out.page.title.assign(desk.heading());
    out.title_arrow = OsdRenderer::kArrowNone;

    const RowCount rows = osd_height();
    const bool at_root = (model.page() == proto::kRootSubmenu);
    const DrawnList drawn = compose_drawn(desk, at);

    const RowSpan<const Drawn> drawn_rows{std::span<const Drawn>{drawn.rows}};
    const RowCount total = RowCount::truncating(drawn.rows.size());
    const app::hd::HdWindow win = out.window(drawn.selected, total);
    out.page.row_count = win.len;

    std::vector<Line> storage = rows.sized_table<std::vector<Line>>();
    const RowSpan<Line> lines{std::span<Line>{storage}};
    compose_lines(lines, desk, at);

    for (const RowIndex row : ui::rows(win.start, win.len)) {
        if (row >= row_after(total))
            break;
        PageRow r;
        r.hd = drawn_rows[row].hd;
        r.has_hd = true;
        const OptionItem& window_item = drawn_rows[row].item.value();
        if (window_item.drawn_row.has_value() && *window_item.drawn_row >= first_row_) {
            const RowCount phys = *window_item.drawn_row - first_row_;
            if (phys < rows) {
                Line& line = lines[row_after(phys)];
                if (!line.emitted) {
                    line.emitted = true;
                    const infra::OptRef<const OptionItem> it = row_at(model, phys);
                    const bool has_ring = at_root && it && kind_rings_at_root(it->kind);
                    r.classic = classic_row(
                        osd_row_at(phys),
                        line.text,
                        {.inverted = it
                             && it->selectable_index.has_value()
                             && *it->selectable_index == sel_,
                         .stippled = it && it->disabled,
                         .leftchar = leftchar_of(osd_row_at(phys), has_ring),
                         .arrow = has_ring ? (OsdRenderer::kArrowLeft | OsdRenderer::kArrowRight)
                                           : OsdRenderer::kArrowNone}
                    );
                }
            }
        }
        if (!out.push(r))
            break;
    }

    for (RowCount r{}; r < rows; r += kOneRow) {
        Line& line = lines[row_after(r)];
        if (line.emitted)
            continue;
        const infra::OptRef<const OptionItem> it = row_at(model, r);
        const bool has_ring = at_root && it && kind_rings_at_root(it->kind);
        PageRow pr;
        pr.classic = classic_row(
            osd_row_at(r),
            line.text,
            {.inverted = it && it->selectable_index.has_value() && *it->selectable_index == sel_,
             .stippled = it && it->disabled,
             .leftchar = leftchar_of(osd_row_at(r), has_ring),
             .arrow = has_ring ? (OsdRenderer::kArrowLeft | OsdRenderer::kArrowRight)
                               : OsdRenderer::kArrowNone}
        );
        pr.has_hd = false;
        if (!out.push(pr))
            break;
    }
    return true;
}

infra::OptRef<const OptionItem> ClassicOptionsView::row_at(
    const OptionsModel& model,
    RowCount row
) const {
    const RowIndex drawn = first_row_ + row;
    for (const std::unique_ptr<OptionItem>& it : model.items()) {
        if (it->drawn_row.has_value() && *it->drawn_row == drawn) {
            return infra::OptRef<const OptionItem>{*it};
        }
    }
    return {};
}

void ClassicOptionsView::track_viewport(const OptionsModel& model) noexcept {
    TASTY_SEAT_BODY(ClassicOptionsView);
    const RowCount rows = osd_height();
    if (rows.empty())
        return;
    if (sel_ == RowIndex{})
        first_row_ = RowIndex{};
    const infra::OptRef<const OptionItem> it = model.at_selectable(sel_);
    if (!it || !it->drawn_row.has_value())
        return;
    const RowIndex drawn = *it->drawn_row;
    if (drawn < first_row_) {
        first_row_ = drawn;
    } else if (drawn >= first_row_ + rows) {
        first_row_ = drawn - rows + kOneRow;
    }
}

Transition ClassicOptionsView::handle(const UiEvent& ev, IOptionsSurface& desk, PageCall& at) {
    TASTY_SEAT_BODY(ClassicOptionsView);
    const OptionsModel& model = desk.model();
    const OptionsKeys keys = OptionsKeys::of(ev);

    if (keys.menu && !keys.pad_back) {
        return Transition::close_all();
    }

    const bool at_root = (model.page() == proto::kRootSubmenu);

    if (keys.back || keys.pad_back || (keys.left && !at_root)) {
        return at_root ? Transition::leave() : Transition::pop();
    }

    if (keys.recent && !keys.select && !keys.plus && !keys.minus) {
        const infra::OptRef<const OptionItem> it = model.at_selectable(sel_);
        if (it && !it->disabled && it->file_row()) {
            return desk.open_recents(*it, at);
        }
        desk.refuse();
        return Transition{};
    }
    if (keys.no_row_key()) {
        if (const std::optional<Transition> ring = ring_transition(at_root, keys))
            return *ring;
        return Transition{};
    }

    const infra::OptRef<const OptionItem> it = model.at_selectable(sel_);
    if (!it) {
        desk.refuse();
        return Transition{};
    }

    if (it->disabled) {
        desk.refuse();
        return Transition{};
    }

    if (keys.select)
        return it->select(desk, at);
    return it->step(
        keys.minus ? CycleDir::Back : CycleDir::Next,
        status_field(it->bits, desk, at.view()),
        desk,
        at
    );
}

MenuMask ClassicOptionsView::mask(const IOptionsSurface& desk, const PageView&) const {
    TASTY_SEAT_BODY(ClassicOptionsView);
    return desk.model().mask();
}

void ClassicOptionsView::set_selection(RowIndex i, IOptionsSurface& desk, PageCall&) {
    TASTY_SEAT_BODY(ClassicOptionsView);
    sel_ = i;
    track_viewport(desk.model());
}

RowIndex ClassicOptionsView::selection() const {
    TASTY_SEAT_BODY(ClassicOptionsView);
    return sel_;
}

bool ClassicOptionsView::empty(const IOptionsSurface& desk, const PageView&) const {
    TASTY_SEAT_BODY(ClassicOptionsView);
    return desk.model().empty_page();
}

}
