// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/confirm_page.h"

#include "app/hd/hd_panel_plan.h"
#include "app/hd/hd_window.h"
#include "app/hd/page_description.h"
#include "ui/confirm_host.h"
#include "ui/draw_classic.h"
#include "ui/osd_renderer.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

bool ConfirmPage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(ConfirmPage);
    (void)out.page.title.assign(spec_.title);
    out.page.shape = app::hd::PageDescription::Shape::Choice;
    out.title_arrow = OsdRenderer::kArrowNone;

    const RowSpan<const std::string_view> body{spec_.body};
    const RowSpan<const std::string_view> choices{spec_.choices};
    const RowCount total = body.size() + choices.size();
    const RowIndex selected = choices.empty() ? RowIndex{} : row_after(body.size()) + sel_.before();

    const app::hd::HdWindow win = out.window(selected, total);

    const auto choice_of = [&](RowIndex at) {
        return RowIndex{} + (at - row_after(body.size()));
    };

    const auto classic_at = [&](RowIndex at) {
        if (at < row_after(body.size())) {
            return classic_row(
                osd_row_at(at.before()),
                body[at],
                {.arrow = OsdRenderer::kArrowNone}
            );
        }
        const RowIndex i = choice_of(at);
        return classic_row(
            osd_row_at(at.before()),
            choices[i],
            {.inverted = sel_ == i, .arrow = OsdRenderer::kArrowNone}
        );
    };

    const RowRange window = rows(win.start, win.len);
    for (const RowIndex at : window) {
        PageRow r;
        r.has_hd = true;
        if (at < row_after(body.size())) {
            r.hd.kind = app::hd::PageDescription::RowKind::Text;
            (void)r.hd.label.assign(body[at]);
        } else {
            r.hd.kind = app::hd::PageDescription::RowKind::Action;
            (void)r.hd.label.assign(choices[choice_of(at)]);
            r.hd.selected = !choices.empty() && at == selected;
        }
        r.classic = classic_at(at);
        if (!out.push(r))
            break;
    }
    for (const RowIndex at : rows(total)) {
        if (window.contains(at))
            continue;
        PageRow r;
        r.classic = classic_at(at);
        if (!out.push(r))
            break;
    }

    for (RowCount line = total; line < kFullOsdRows; line += kOneRow) {
        PageRow r;
        r.classic = classic_row(osd_row_at(line), {}, {.arrow = OsdRenderer::kArrowNone});
        if (!out.push(r))
            break;
    }
    return true;
}

Transition ConfirmPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(ConfirmPage);
    if (!spec_.host)
        return Transition::pop();
    if (ev.buttons.intersects({UiEvent::Menu}))
        return spec_.host->on_cancel();
    if (ev.buttons.intersects({UiEvent::Select})) {
        return spec_.host->on_confirm(sel_);
    }

    const std::size_t n = spec_.choices.size();
    if (n != 0 && app::hd::choices_in_a_row(n)) {
        if (ev.buttons.intersects({UiEvent::Left}) && sel_ > RowIndex{}) {
            set_selection(sel_ - kOneRow);
        } else if (
            ev.buttons.intersects({UiEvent::Right})
            && sel_ + kOneRow < row_after(RowCount::truncating(n))
        ) {
            set_selection(sel_ + kOneRow);
        }
    }
    return Transition{};
}

}
