// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_prompt_page.h"

#include <array>
#include <cstddef>

#include "app/hd/page_description.h"
#include "ui/draw_classic.h"
#include "ui/page_walk.h"

namespace mister::ui {

namespace {

constexpr std::array<proto::OsdRow, 3> kLineRows{
    proto::OsdRow{3},
    proto::OsdRow{5},
    proto::OsdRow{7}
};

}

PageFacts HdPromptPage::facts() const {
    TASTY_SEAT_BODY(HdPromptPage);
    PageFacts f{};
    f.wake_every_round = !finished();
    f.allows_global_hotkeys = false;
    return f;
}

bool HdPromptPage::describe(app::hd::PageDescription& out, const PageView& at) const {
    TASTY_SEAT_BODY(HdPromptPage);
    Face f = face(at);
    app::hd::PageDescription desc{};
    (void)desc.title.assign(f.title);
    desc.shape = app::hd::PageDescription::Shape::Canvas;
    desc.confirm = out.confirm;
    desc.canvas = f.canvas;
    (void)desc.canvas.prompt.assign(f.prompt);
    (void)desc.footer.assign(f.footer);
    (void)desc.help.assign(f.help);
    out = desc;
    return true;
}

bool HdPromptPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(HdPromptPage);
    const Face f = face(at);
    (void)out.page.title.assign(f.title);
    out.title_arrow = OsdRenderer::kArrowNone;
    const std::array<std::string_view, kLineRows.size()> lines{f.prompt, f.help, f.footer};
    RowCount total{};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].empty())
            continue;
        PageRow r;
        r.has_hd = true;
        r.hd.kind = app::hd::PageDescription::RowKind::Text;
        (void)r.hd.label.assign(lines[i]);
        r.classic = classic_row(kLineRows[i], lines[i], {.arrow = OsdRenderer::kArrowNone});
        if (!out.push(r))
            break;
        total += kOneRow;
    }
    out.page.first = RowIndex{};
    out.page.total = total;
    return true;
}

}
