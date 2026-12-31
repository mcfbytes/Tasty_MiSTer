// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/confirm_page.h"

#include <utility>

#include "app/hd/hd_panel_plan.h"
#include "app/hd/hd_window.h"
#include "app/hd/page_description.h"
#include "ui/draw_classic.h"
#include "ui/osd_renderer.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

bool ConfirmPage::walk(PageWalk& out, const PageView&) const {
    TASTY_SEAT_BODY(ConfirmPage);
    (void)out.page.title.assign(spec_.title);
    out.page.shape = app::hd::PageDescription::Shape::Choice;
    out.title_arrow = OsdRenderer::kArrowNone;

    const RowCount body = spec_.body.size();
    const RowSpan<const std::string_view> choices{spec_.choices};
    const RowCount total = body + choices.size();
    const RowIndex selected = choices.empty() ? RowIndex{} : row_after(body) + sel_.before();

    const app::hd::HdWindow win = out.window(selected, total);

    const auto choice_of = [&](RowIndex row) {
        return RowIndex{} + (row - row_after(body));
    };

    const auto classic_at = [&](RowIndex row) {
        if (row < row_after(body)) {
            return classic_row(
                osd_row_at(row.before()),
                spec_.body[row],
                {.arrow = OsdRenderer::kArrowNone}
            );
        }
        const RowIndex i = choice_of(row);
        return classic_row(
            osd_row_at(row.before()),
            choices[i],
            {.inverted = sel_ == i, .arrow = OsdRenderer::kArrowNone}
        );
    };

    const RowRange window = rows(win.start, win.len);
    for (const RowIndex row : window) {
        PageRow r;
        r.has_hd = true;
        if (row < row_after(body)) {
            r.hd.kind = app::hd::PageDescription::RowKind::Text;
            (void)r.hd.label.assign(spec_.body[row]);
        } else {
            r.hd.kind = app::hd::PageDescription::RowKind::Action;
            (void)r.hd.label.assign(choices[choice_of(row)]);
            r.hd.selected = !choices.empty() && row == selected;
        }
        r.classic = classic_at(row);
        if (!out.push(r))
            break;
    }
    for (const RowIndex row : rows(total)) {
        if (window.contains(row))
            continue;
        PageRow r;
        r.classic = classic_at(row);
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

Transition ConfirmPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(ConfirmPage);

    if (!spec_.ask && spec_.unasked == Unasked::AnyKeyPops)
        return ev.buttons != UiButtonMask{} ? Transition::pop() : Transition{};
    const bool cancel = ev.buttons.intersects({UiEvent::Menu});
    if (cancel || ev.buttons.intersects({UiEvent::Select})) {
        if (spec_.ask) {
            answer_ = ConfirmAnswer{.ask = spec_.ask};
            if (!cancel)
                answer_->choice = sel_;
            return Transition{};
        }
        if (spec_.unasked == Unasked::ShowConsole)
            return cancel ? Transition::pop() : Transition::replace(PageId::FbTerminal);
        return spec_.unasked == Unasked::CloseAll ? Transition::close_all() : Transition::leave();
    }

    const std::size_t n = spec_.choices.size();
    if (n != 0 && app::hd::choices_in_a_row(n)) {
        if (ev.buttons.intersects({UiEvent::Left}) && sel_ > RowIndex{}) {
            set_selection(sel_ - kOneRow, at);
        } else if (
            ev.buttons.intersects({UiEvent::Right})
            && sel_ + kOneRow < row_after(RowCount::truncating(n))
        ) {
            set_selection(sel_ + kOneRow, at);
        }
    }
    return Transition{};
}

std::optional<PopupAnswer> ConfirmPage::take_answer() {
    TASTY_SEAT_BODY(ConfirmPage);
    if (!answer_)
        return std::nullopt;
    return PopupAnswer{.arm = *std::exchange(answer_, std::nullopt)};
}

}
