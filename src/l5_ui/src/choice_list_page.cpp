// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/choice_list_page.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "app/ui_request.h"
#include "infra/indexed_array.h"
#include "ui/core_port.h"
#include "ui/draw_classic.h"
#include "ui/options_keys.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr std::string_view kCancel = "           Cancel";

}

ChoiceListPage::ChoiceListPage(PageCall& at) {
    TASTY_SEAT_BODY(ChoiceListPage);
    const app::LoadChoiceAsk* asked = at.ctx.core.choice();
    if (asked == nullptr)
        return;
    ask_ = *asked;
    at.ctx.core.opened(ask_.asked);
}

RowCount ChoiceListPage::choices_() const noexcept {
    return std::min(RowCount::truncating(ask_.offered().size()), kFullOsdRows - kOneRow);
}

RowIndex ChoiceListPage::cancel_row_() const noexcept {
    return row_after(choices_());
}

MenuMask ChoiceListPage::mask(const PageView&) const {
    TASTY_SEAT_BODY(ChoiceListPage);
    return dense_mask(choices_() + kOneRow);
}

bool ChoiceListPage::walk(PageWalk& out, const PageView&) const {
    TASTY_SEAT_BODY(ChoiceListPage);
    (void)out.page.title.assign(ask_.title.view());
    out.title_arrow = OsdRenderer::kArrowNone;
    const auto line = [&out](RowIndex index, std::string_view text, bool inverted) {
        PageRow row;
        row.classic = classic_row(osd_row_at(index.before()), text, {.inverted = inverted});
        (void)out.push(row);
    };
    for (const RowIndex r : rows(choices_()))
        line(r, std::string{" "}.append(infra::at_index(ask_.offered(), r).view()), sel_ == r);
    const RowIndex cancel_line = last_row(osd_height());
    for (RowIndex index = cancel_row_(); index < cancel_line; index += kOneRow)
        line(index, {}, false);
    line(cancel_line, kCancel, sel_ == cancel_row_());
    return true;
}

Transition ChoiceListPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(ChoiceListPage);
    const OptionsKeys k = OptionsKeys::of(ev);
    if (k.menu || k.left)
        return Transition::pop();
    if (!k.select)
        return Transition{};
    if (choices_().contains(sel_))
        pick_(sel_, at);
    return Transition::close_all();
}

void ChoiceListPage::pick_(RowIndex row, PageCall& at) {
    const app::UiRequest::LoadFile again{
        .index = ask_.index,
        .choice = row.load_choice(),
        .item = ask_.item,
        .scope = ask_.scope,
        .path = ask_.path
    };
    if (!push_ask(at.ctx.ui_requests, again))
        refusals_.add();
}

}
