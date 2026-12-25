// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/uart_mode_page.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>

#include "app/card_file.h"
#include "app/identity_latch.h"
#include "app/uart_persist.h"
#include "infra/message_sum.h"
#include "ui/centre_in.h"
#include "ui/draw_classic.h"
#include "ui/options_keys.h"
#include "ui/page_context.h"
#include "ui/page_walk.h"
#include "ui/uart_steps.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

using app::UartMode;

constexpr std::array kModes{
    UartMode::None,
    UartMode::Ppp,
    UartMode::Console,
    UartMode::Midi,
    UartMode::Modem,
    UartMode::Udp,
    UartMode::Sni
};
constexpr std::string_view kExit = "            exit";

constexpr std::string_view kSniDaemon = "snid";

constexpr RowIndex row_of(UartMode m) noexcept {
    return RowIndex::truncating(infra::ordinal(m));
}

}

void UartModePage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(UartModePage);
    desk_.bind(ctx);
    const std::optional<app::SessionIdentity> id = ctx.identity.copy();
    sni_offered_ = id && id->policy().serial_sni && app::card_has_file(ctx.files, kSniDaemon);
    sel_ = row_of(desk_.live().mode);
}

bool UartModePage::listed_(UartMode m) const noexcept {
    const bool runs = desk_.live().mode == m;
    if (m == UartMode::Udp)
        return runs;
    if (m == UartMode::Sni)
        return runs || sni_offered_;
    return true;
}

MenuMask UartModePage::mask() const {
    TASTY_SEAT_BODY(UartModePage);
    MenuMask m = row_bit(kExitRow);
    for (const UartMode mode : kModes)
        if (listed_(mode))
            m = m.with(row_of(mode));
    return m;
}

bool UartModePage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(UartModePage);
    (void)out.page.title.assign("UART MODE");
    out.title_arrow = OsdRenderer::kArrowNone;
    const auto line = [&out](RowIndex at, std::string_view text, bool inverted) {
        PageRow row;
        row.classic = classic_row(osd_row_at(at.before()), text, {.inverted = inverted});
        (void)out.push(row);
    };
    constexpr RowCount kListed{14};
    const RowCount shown = RowCount::truncating(std::ranges::count_if(kModes, [this](UartMode m) {
        return listed_(m);
    }));
    const RowIndex exit_line = last_row(osd_height());
    const RowIndex top = row_after(CentreIn{kListed}.before(shown));
    for (const RowIndex r : rows(top.before()))
        line(r, {}, false);
    RowIndex at = top;
    for (const UartMode m : kModes) {
        if (!listed_(m))
            continue;
        line(at, std::string{"         "}.append(uart_mode_name(m)), sel_ == row_of(m));
        at += kOneRow;
    }
    for (; at < exit_line; at += kOneRow)
        line(at, {}, false);
    line(exit_line, kExit, sel_ == kExitRow);
    return true;
}

Transition UartModePage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(UartModePage);
    const OptionsKeys k = OptionsKeys::of(ev);
    if (k.menu)
        return Transition::pop();
    if (!k.select)
        return Transition{};
    for (const UartMode m : kModes) {
        if (sel_ != row_of(m) || !listed_(m))
            continue;

        (void)desk_.enter(app::entered_mode(desk_.live(), m), SerialDesk::Apply::Enter);
    }
    return Transition::pop();
}

}
