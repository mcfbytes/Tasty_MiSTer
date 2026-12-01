// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/hd/page_description.h"
#include "app/types.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"

namespace mister::app::hd {

using HdCaption = FixedStr<48, StrFit::Clip>;

inline constexpr std::string_view kHdShelfCaption = "Recent games";
inline constexpr std::string_view kHdStripCaption = "Quick actions";

inline constexpr std::string_view kHdLoadingCaption = "Loading";
inline constexpr std::string_view kHdLoadedCaption = "Ready";

[[nodiscard]] constexpr HdCaption hd_gauge_caption(const PageDescription::Gauge& g) noexcept {
    HdCaption out{};
    switch (g.kind) {
        case PageDescription::Gauge::Kind::Indeterminate:
            (void)out.assign(kHdLoadingCaption);
            break;
        case PageDescription::Gauge::Kind::Determinate:
            (void)out.assign(g.fill.text().view());
            (void)out.append("%");
            break;
        case PageDescription::Gauge::Kind::Complete:
            (void)out.assign(kHdLoadedCaption);
            break;
    }
    return out;
}

[[nodiscard]] constexpr HdCaption hd_now_playing(std::string_view core) noexcept {
    HdCaption out{};
    (void)out.assign("NOW PLAYING");
    if (!core.empty()) {
        (void)out.append(" \u00B7 ");
        (void)out.append(core);
    }
    return out;
}

[[nodiscard]] constexpr HdCaption hd_count_text(RowCount n, std::string_view word) noexcept {
    HdCaption out{};
    (void)out.assign(n.text().view());
    if (word.empty())
        return out;
    (void)out.append(" ");
    (void)out.append(word);
    return out;
}

struct HdScrollCounts {
    HdCaption above{};
    HdCaption below{};
    HdCaption above_n{};
    HdCaption below_n{};
};

[[nodiscard]] constexpr HdScrollCounts hd_scroll_counts(
    RowIndex first,
    RowCount shown,
    RowCount total
) noexcept {
    const RowCount above = first.before();
    const RowCount below = infra::affine::saturating_sub(total, above + shown);
    return HdScrollCounts{
        hd_count_text(above, "above"),
        hd_count_text(below, "below"),
        hd_count_text(above, {}),
        hd_count_text(below, {})
    };
}

}
