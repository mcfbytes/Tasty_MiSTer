// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/uart_baud_page.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "app/process_integration.h"
#include "app/uart_mode_facts.h"
#include "ui/centre_in.h"
#include "ui/draw_classic.h"
#include "ui/options_keys.h"
#include "ui/page_context.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr std::string_view kExit = "            exit";

}

void UartBaudPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(UartBaudPage);
    sel_ = desk_.pick(at.view()).row();
}

RowIndex UartBaudPage::exit_row_(const PageView& at) const noexcept {
    return row_after(std::max(desk_.speeds(at).row_count(), kOneRow));
}

MenuMask UartBaudPage::mask(const PageView& at) const {
    TASTY_SEAT_BODY(UartBaudPage);
    return dense_mask(desk_.speeds(at).row_count()).with(exit_row_(at));
}

bool UartBaudPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(UartBaudPage);
    (void)out.page.title.assign("UART Baud Rate");
    out.title_arrow = OsdRenderer::kArrowNone;
    const auto line = [&out](RowIndex index, std::string_view text, bool inverted) {
        PageRow row;
        row.classic = classic_row(osd_row_at(index.before()), text, {.inverted = inverted});
        (void)out.push(row);
    };
    const SpeedList speeds = desk_.speeds(at);
    const RowIndex exit_line = last_row(osd_height());
    const RowCount past_first = std::max(speeds.row_count(), kOneRow) - kOneRow;
    const RowIndex top = row_after(CentreIn{kFullOsdRows}.before(past_first));
    for (const RowIndex r : rows(top.before()))
        line(r, {}, false);
    RowIndex index = top;
    for (const RowIndex r : rows(speeds.row_count())) {
        const std::string text = std::string{" "}.append(
            speeds.label_at(SpeedList::Pick::at_row(r))
        );
        line(index, text, sel_ == r);
        index += kOneRow;
    }
    for (; index < exit_line; index += kOneRow)
        line(index, {}, false);
    line(exit_line, kExit, sel_ == exit_row_(at));
    return true;
}

Transition UartBaudPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(UartBaudPage);
    const OptionsKeys k = OptionsKeys::of(ev);
    if (k.menu)
        return Transition::pop();
    if (!k.select)
        return Transition{};
    if (desk_.speeds(at.view()).row_count().contains(sel_))
        pick_(SpeedList::Pick::at_row(sel_), at);
    return Transition::pop();
}

void UartBaudPage::pick_(SpeedList::Pick pos, PageCall& at) {
    const cores::BaudRate speed = desk_.speeds(at.view()).at(pos);
    const bool plain = app::uart_mode_facts(desk_.live(at.view()).mode).space
        == app::BaudSpace::Uart;
    if (!desk_.latch(speed, plain ? SerialDesk::Apply::Restart : SerialDesk::Apply::PicksOnly, at))
        return;
    if (!plain && !app::proc::mlinkutil_baud(speed))
        desk_.refuse();
}

}
