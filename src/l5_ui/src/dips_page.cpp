// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/dips_page.h"

#include <optional>
#include <string>
#include <string_view>

#include "app/hd/hd_window.h"
#include "ui/draw_classic.h"
#include "ui/page_ask.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

struct Layout {
    RowIndex lead{};
    RowCount total{};
    RowIndex reset{};
};

Layout layout_for(RowCount count, RowCount rows) noexcept {
    Layout l;

    const RowCount needed = count + kOneRow;
    const bool fits = needed <= rows;
    constexpr std::uint32_t kHalfDivisor = 2;
    l.lead = (fits && count < rows - kOneRow)
        ? row_after(infra::affine::saturating_sub(rows - kOneRow, count) / kHalfDivisor)
        : RowIndex{};

    l.reset = fits ? last_row(rows) : row_after(count);
    l.total = fits ? rows : needed;
    return l;
}

}

std::string dip_row_text(const app::DipLabels::Row& row, proto::DipChoice current) {
    const std::string_view id = current.within(row.choices) ? current.pick(row.ids).view()
                                                            : std::string_view{};

    return std::string{format_key_value(row.name.view(), id).view()};
}

void DipsPage::on_enter(PageCall&) {
    TASTY_SEAT_BODY(DipsPage);
}

void DipsPage::save_dips(PageCall& at) {
    TASTY_SEAT_BODY(DipsPage);
    if (!push_ask(at.ctx.ui_requests, app::UiRequest::SaveDips{}))
        refusals_.add();
}

template <class A>
void DipsPage::push_op(const A& op, PageCall& at) {
    TASTY_SEAT_BODY(DipsPage);
    if (!at.ctx.link_tx || !at.ctx.link_tx->push(op))
        refusals_.add();
}

bool DipsPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(DipsPage);
    (void)out.page.title.assign("DIP Switches");
    out.title_arrow = OsdRenderer::kArrowNone;

    const RowCount count = RowCount::of(at.menu.dips.labels.count);
    const RowCount height = osd_height();
    const Layout l = layout_for(count, height);
    const RowCount total = count + kOneRow;
    const RowIndex selected = sel_ <= reset_row(at) ? sel_ : RowIndex{};

    const app::hd::HdWindow win = out.window(selected, total);
    const RowCount win_first = win.start.before();
    const RowCount win_count = win.len;
    const RowCount win_last = win_first + win_count;

    const auto row_of = [&](RowIndex index) -> std::optional<RowIndex> {
        if (height.empty())
            return std::nullopt;
        const RowIndex virt = index < reset_row(at) ? l.lead + index.before() : l.reset;
        if (virt < first_row_)
            return std::nullopt;
        const RowCount offset = virt - first_row_;
        if (offset >= height)
            return std::nullopt;
        return row_after(offset);
    };
    const auto classic_at = [&](RowIndex index) {
        const RowIndex virt = first_row_ + index.before();
        std::string s;
        bool selected_row = false;
        if (virt >= l.lead && virt - l.lead < count) {
            const RowIndex dip_row = row_after(virt - l.lead);
            const proto::DipRowIndex dip_at = dip_row_of(dip_row);
            s = dip_row_text(at.menu.dips.row(dip_at), at.menu.dips.current(dip_at));
            selected_row = sel_ == dip_row;
        } else if (virt == l.reset) {
            s = "       Reset to apply";
            selected_row = sel_ == reset_row(at);
        }
        return classic_row(
            osd_row_at(index.before()),
            s,
            {.inverted = selected_row,
             .stippled = false,
             .leftchar = leftchar_of(index, height),
             .arrow = OsdRenderer::kArrowNone}
        );
    };

    for (const RowIndex i : rows(win_count)) {
        const RowIndex index = i + win_first;
        PageRow r;
        r.has_hd = true;
        if (index.before() < count) {
            const proto::DipRowIndex dip_at = dip_row_of(index);
            const app::DipLabels::Row& d = at.menu.dips.row(dip_at);
            std::string_view name = d.name.view();
            while (!name.empty() && name.back() == ' ')
                name.remove_suffix(1);
            (void)r.hd.label.assign(name);
            r.hd.kind = app::hd::PageDescription::RowKind::Value;
            const proto::DipChoice current = at.menu.dips.current(dip_at);
            const std::string_view id = current.within(d.choices) ? current.pick(d.ids).view()
                                                                  : std::string_view{};
            (void)r.hd.value.assign(id);
            r.hd.selected = sel_ == index;
        } else {
            r.hd.kind = app::hd::PageDescription::RowKind::Action;
            (void)r.hd.label.assign("Reset to apply");
            r.hd.selected = sel_ == reset_row(at);
        }
        if (const std::optional<RowIndex> vr = row_of(index))
            r.classic = classic_at(*vr);
        if (!out.push(r))
            break;
    }

    for (const RowIndex r : rows(height)) {
        const RowIndex virt = first_row_ + r.before();
        std::optional<RowIndex> index{};
        if (virt >= l.lead && virt - l.lead < count) {
            index = row_after(virt - l.lead);
        } else if (virt == l.reset) {
            index = reset_row(at);
        }
        if (index && index->before() >= win_first && index->before() < win_last)
            continue;
        PageRow row;
        row.classic = classic_at(r);
        if (!out.push(row))
            break;
    }
    return true;
}

void DipsPage::track_viewport(PageCall& at) noexcept {
    TASTY_SEAT_BODY(DipsPage);
    const RowCount height = osd_height();
    if (height.empty())
        return;
    const Layout l = layout_for(RowCount::of(at.menu.dips.labels.count), height);
    if (l.total <= height) {
        first_row_ = RowIndex{};
        return;
    }
    const RowIndex virt = sel_ < reset_row(at.view()) ? l.lead + sel_.before() : l.reset;
    if (sel_ == RowIndex{})
        first_row_ = RowIndex{};
    if (virt < first_row_) {
        first_row_ = virt;
    } else if (virt - first_row_ >= height) {
        first_row_ = virt - (height - kOneRow);
    }
}

std::optional<Glyph> DipsPage::leftchar_of(RowIndex at, RowCount height) const noexcept {
    if (at == RowIndex{} && first_row_ != RowIndex{})
        return Glyph::ArrowUp;
    if (at + kOneRow == row_after(height))
        return Glyph::ArrowDown;
    return std::nullopt;
}

Transition DipsPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(DipsPage);
    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Left})) {

        save_dips(at);
        return Transition::pop();
    }
    if (!ev.buttons.intersects({UiEvent::Select}))
        return Transition{};

    if (sel_ == reset_row(at.view())) {

        save_dips(at);
        push_op(proto::LinkOp::PulseOption{.bit = proto::kResetBit}, at);
        return Transition::close_all();
    }
    if (sel_ < reset_row(at.view())) {
        const proto::DipRowIndex dip_at = dip_row_of(sel_);
        const app::DipLabels::Row& row = at.menu.dips.row(dip_at);
        if (row.choices.empty()) {
            refusals_.add();
            return Transition{};
        }

        const proto::DipChoice next = at.menu.dips.current(dip_at).next(row.choices);
        push_op(proto::LinkOp::SetDip{.row = dip_at, .choice = next}, at);
        return Transition{};
    }
    refusals_.add();
    return Transition{};
}

}
