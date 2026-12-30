// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/select_ini_page.h"

#include <string>
#include <string_view>

#include "ui/draw_classic.h"
#include "ui/osd_renderer.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr char kStipple = '\x0b';
constexpr char kXorChar = '\x0c';

constexpr std::string_view kTitle = "Select INI";
constexpr std::string_view kHelp = "  Use dpad/cursor to select";
constexpr std::string_view kMainPad = "            ";
constexpr std::string_view kAlt1Pad = "      ";
constexpr std::string_view kAlt3Pad = "        ";
constexpr std::string_view kAlt2Pad = "            ";

constexpr proto::OsdRow kHelpRow{4};
constexpr proto::OsdRow kMainRow{7};
constexpr proto::OsdRow kAlt13Row{9};
constexpr proto::OsdRow kAlt2Row{11};

}

void SelectIniPage::on_enter(PageCall&) {
    TASTY_SEAT_BODY(SelectIniPage);
}

bool SelectIniPage::offers(svc::IniChoice c, const PageView& at) const noexcept {
    TASTY_SEAT_BODY(SelectIniPage);
    return at.ctx.ini.sample().value.has(c);
}

PageFacts SelectIniPage::facts() const {
    TASTY_SEAT_BODY(SelectIniPage);
    PageFacts f = kDefaultPageFacts;
    f.osd_rows = kFullOsdRows;
    f.wake_every_round = true;
    return f;
}

std::string SelectIniPage::row_text(proto::OsdRow row, const PageView& at) const {
    TASTY_SEAT_BODY(SelectIniPage);
    const app::IniCell::Sample s = at.ctx.ini.sample();
    const svc::IniCatalog& cat = s.value;
    const auto label = [&cat](svc::IniChoice c) {
        return cat.index.label_for(c);
    };

    if (row == kHelpRow)
        return std::string{kHelp};
    if (row == kMainRow)
        return std::string{kMainPad} + label(svc::IniChoice::Main);
    if (row == kAlt2Row) {
        std::string text{kAlt2Pad};
        if (!cat.has(svc::IniChoice::Alt2))
            text.push_back(kStipple);
        text += label(svc::IniChoice::Alt2);
        if (!cat.has(svc::IniChoice::Alt2))
            text.push_back(kStipple);
        return text;
    }
    if (row == kAlt13Row) {
        std::string text{kAlt1Pad};
        if (!cat.has(svc::IniChoice::Alt1))
            text.push_back(kStipple);
        text += label(svc::IniChoice::Alt1);
        if (!cat.has(svc::IniChoice::Alt1))
            text.push_back(kStipple);
        text += kAlt3Pad;
        if (!cat.has(svc::IniChoice::Alt3))
            text.push_back(kStipple);
        text += label(svc::IniChoice::Alt3);
        if (!cat.has(svc::IniChoice::Alt3))
            text.push_back(kStipple);
        return text;
    }
    return {};
}

bool SelectIniPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(SelectIniPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowNone;
    const RowCount height = osd_height();
    for (const RowIndex r : rows(height)) {
        const OsdRow line = osd_row_at(r.before());
        PageRow row;
        row.classic = classic_row(line, row_text(line, at), {});
        if (!out.push(row))
            break;
    }
    return true;
}

Transition SelectIniPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(SelectIniPage);
    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Up}))
        return leave_(at);

    if (ev.buttons.intersects({UiEvent::Left})) {
        switch_to_(svc::IniChoice::Alt1, at);
    } else if (ev.buttons.intersects({UiEvent::Down})) {
        switch_to_(svc::IniChoice::Alt2, at);
    } else if (ev.buttons.intersects({UiEvent::Right})) {
        switch_to_(svc::IniChoice::Alt3, at);
    }
    return Transition{};
}

Transition SelectIniPage::leave_(PageCall& at) {
    TASTY_SEAT_BODY(SelectIniPage);
    const app::IniCell::Sample s = at.ctx.ini.sample();
    if (s && s.value.active != svc::IniChoice::Main) {
        (void)push_ask(at.ctx.ui_requests, app::UiRequest::SwitchIni{.ini = svc::IniChoice::Main});
    }
    return Transition::leave();
}

void SelectIniPage::switch_to_(svc::IniChoice c, PageCall& at) {
    TASTY_SEAT_BODY(SelectIniPage);
    if (!offers(c, at.view()))
        return;
    (void)push_ask(at.ctx.ui_requests, app::UiRequest::SwitchIni{.ini = c});
}

Transition SelectIniPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(SelectIniPage);
    at.ctx.disk_activity.request();
    return Transition{};
}

}
