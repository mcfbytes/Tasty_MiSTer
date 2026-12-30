// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/indicator_page.h"

#include <array>
#include <span>

#include "ui/osd_renderer.h"
#include "ui/page_context.h"

namespace mister::ui {

static_assert(
    proto::kInfoMaxWidth == proto::OsdColCount::saturating(IndicatorCanvas::Line::kCapacity),
    "a canvas line is as wide as the widest info line"
);

PageFacts IndicatorPage::facts() const {
    TASTY_SEAT_BODY(IndicatorPage);
    PageFacts f{};
    f.has_title_strip = false;
    f.keys = PageKeys::Below;
    f.counts_as_menu_present = false;
    f.indicator_board = true;
    return f;
}

IndicatorBadge IndicatorPage::badge_(const PageView& at) const noexcept {
    IndicatorBadge::Lines lines{};
    std::size_t n = 0;
    for (proto::OsdRow row{}; n < lines.size(); row += proto::kOneOsdRow) {
        const infra::OptRef<const IndicatorCanvas> line = at.ctx.indicators->line(row);
        if (!line)
            break;
        lines[n++] = *line;
    }
    return IndicatorBadge{std::span<const IndicatorCanvas>{lines}.first(n)};
}

std::optional<proto::InfoWindow> IndicatorPage::info_window(const PageView& at) const {
    TASTY_SEAT_BODY(IndicatorPage);
    const IndicatorBadge badge = badge_(at);
    if (badge.height() == proto::OsdRowCount{})
        return std::nullopt;
    return proto::InfoWindow{
        .x = proto::kInfoOriginX,
        .y = proto::kInfoWindowY,
        .width = badge.width(),
        .height = badge.height()
    };
}

app::InfoAnchor IndicatorPage::info_anchor(const PageView& at) const {
    TASTY_SEAT_BODY(IndicatorPage);
    return at.ctx.indicators->anchor();
}

void IndicatorPage::render(OsdRenderer& out, const PageView& at) const {
    TASTY_SEAT_BODY(IndicatorPage);
    const IndicatorBadge badge = badge_(at);
    for (proto::OsdRow row{}; badge.height().covers(row); row += proto::kOneOsdRow) {
        out.columns(row, badge.row(row));
    }
}

std::unique_ptr<Page> make_indicator_page() {
    return std::make_unique<IndicatorPage>();
}

}
