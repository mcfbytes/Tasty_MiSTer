// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <array>
#include <cstdint>
#include <utility>

#include "app/hd/hd_px.h"
#include "app/hd/hd_reading.h"
#include "app/hd/icon_edge.h"
#include "app/hd/pixel_em.h"
#include "app/output_size.h"
#include "infra/percent.h"

namespace mister::app::hd {

[[nodiscard]] constexpr HdPx hd_sep_h(HdPx row_h) noexcept {
    constexpr std::int32_t kSeparatorDivisor = 2;
    return row_h / kSeparatorDivisor;
}

struct HdMetrics {
    HdPx tier{720};
    HdPx font_hero{};
    HdPx font_title{};
    HdPx font_section{};
    HdPx font_body{};
    HdPx font_caption{};
    HdPx font_small{};
    HdPx inset_x{};
    HdPx inset_y{};
    HdPx pad_right{};
    HdPx header_gap{};
    HdPx list_top{};
    HdPx help_top{};
    HdPx help_pad{};
    HdPx gap{};
    HdPx row_h{};
    HdPx row_pad{};
    HdPx card_pad{};
    HdPx radius_md{};
    HdPx radius_sm{};
    HdPx stroke{1};
    HdPx focus_stroke{1};
    HdPx ring_w{1};
    HdPx press_edge{1};
    HdPx glyph{};
    IconEdge icon{};
    IconEdge icon_hub{};
    HdPx button_h{};
    HdPx track_h{};
};

[[nodiscard]] constexpr HdPx hd_tier(OutputPixels h) noexcept {
    constexpr std::array<std::pair<OutputPixels, HdPx>, 4> kCeilings{
        {{OutputPixels{400}, HdPx{240}},
         {OutputPixels{520}, HdPx{480}},
         {OutputPixels{660}, HdPx{540}},
         {OutputPixels{900}, HdPx{720}}}
    };
    constexpr HdPx kTop{1080};
    for (const auto& [below, tier] : kCeilings)
        if (h < below)
            return tier;
    return kTop;
}

[[nodiscard]] constexpr HdMetrics hd_metrics(OutputSize out) noexcept {
    struct Rung {
        HdPx tier;
        HdPx hero, title, section, body, caption, small;
        IconEdge icon, icon_hub;
        HdPx radius_md, radius_sm;
    };

    constexpr Rung kLadder[] = {
        {240, 14, 12, 11, 10, 9, 8, 12, 14, 2, 1},
        {480, 22, 18, 17, 16, 14, 13, 18, 22, 3, 2},
        {540, 24, 20, 18, 17, 15, 14, 18, 22, 4, 2},
        {720, 29, 23, 21, 19, 17, 16, 22, 28, 6, 3},
        {1080, 43, 35, 31, 28, 26, 24, 28, 36, 8, 4},
    };
    constexpr std::size_t kDefaultRung = 3;

    constexpr HdPx kBaseTier{720};

    constexpr HdPx kPadRight{28}, kHeaderGap{4}, kListTop{116}, kHelpPad{16}, kHelpBar{56},
        kGap{12}, kRowH{42}, kRowPad{12}, kCardPad{7}, kGlyph{24}, kButtonH{56}, kTrackH{8};

    constexpr infra::Percent kInset = infra::Percent::clamped(5);
    constexpr std::uint32_t kMille = 1000;
    constexpr Ratio kStroke{.num = Ratio::Term::of(2), .den = Ratio::Term::of(kMille)};
    constexpr Ratio kFocus{.num = Ratio::Term::of(4), .den = Ratio::Term::of(kMille)};
    constexpr Ratio kRing{.num = Ratio::Term::of(6), .den = Ratio::Term::of(kMille)};
    constexpr Ratio kPress{.num = Ratio::Term::of(8), .den = Ratio::Term::of(kMille)};
    constexpr HdPx kHairline{1};
    HdMetrics m{};
    m.tier = hd_tier(out.h);
    Rung r = kLadder[kDefaultRung];
    for (const Rung& x : kLadder)
        if (x.tier == m.tier)
            r = x;
    const Ratio at_tier = m.tier.over(kBaseTier);
    const HdPx ih = HdPx::of(out.h);
    m.font_hero = r.hero;
    m.font_title = r.title;
    m.font_section = r.section;
    m.font_body = r.body;
    m.font_caption = r.caption;
    m.font_small = r.small;
    m.radius_md = r.radius_md;
    m.radius_sm = r.radius_sm;
    m.inset_x = HdPx::of(out.w.percent_rounded(kInset));
    m.inset_y = HdPx::of(out.h.percent_rounded(kInset));
    m.pad_right = kPadRight.scaled(at_tier);
    m.header_gap = kHeaderGap.scaled(at_tier);
    m.list_top = m.inset_y + kListTop.scaled(at_tier);
    m.help_pad = kHelpPad.scaled(at_tier);
    m.help_top = ih - (m.inset_y + kHelpBar.scaled(at_tier));
    m.gap = kGap.scaled(at_tier);
    m.row_h = kRowH.scaled(at_tier);
    m.row_pad = kRowPad.scaled(at_tier);
    m.card_pad = kCardPad.scaled(at_tier);
    m.stroke = std::max(kHairline, ih.scaled(kStroke));
    m.focus_stroke = std::max(kHairline, ih.scaled(kFocus));
    m.ring_w = std::max(kHairline, ih.scaled(kRing));
    m.press_edge = std::max(kHairline, ih.scaled(kPress));
    m.glyph = kGlyph.scaled(at_tier);
    m.icon = r.icon;
    m.icon_hub = r.icon_hub;
    m.button_h = kButtonH.scaled(at_tier);
    m.track_h = kTrackH.scaled(at_tier);
    return m;
}

[[nodiscard]] constexpr HdMetrics hd_under_band(HdMetrics m, HdPx band_h) noexcept {
    if (band_h <= HdPx{})
        return m;
    m.list_top = m.list_top - m.inset_y + m.gap;
    m.inset_y = m.gap;
    m.help_top -= band_h;
    return m;
}

[[nodiscard]] constexpr HdMetrics hd_reading_type(HdMetrics m, HdTextSize size) noexcept {
    if (size == HdTextSize::Normal)
        return m;
    constexpr Ratio kStep{.num = Ratio::Term::of(5), .den = Ratio::Term::of(4)};
    m.font_hero = m.font_hero.scaled(kStep);
    m.font_title = m.font_title.scaled(kStep);
    m.font_section = m.font_section.scaled(kStep);
    m.font_body = m.font_body.scaled(kStep);
    m.font_caption = m.font_caption.scaled(kStep);
    m.font_small = m.font_small.scaled(kStep);
    m.row_h = m.row_h.scaled(kStep);
    m.button_h = m.button_h.scaled(kStep);
    m.list_top = m.inset_y + (m.list_top - m.inset_y).scaled(kStep);
    return m;
}

[[nodiscard]] constexpr HdMetrics hd_snap_type(HdMetrics m, PixelEm em) noexcept {
    if (em.is_vector())
        return m;
    const HdPx e = em.smallest_type();
    constexpr Ratio kBodyRow{.num = Ratio::Term::of(3), .den = Ratio::Term::of(4)};
    const HdPx body_up = m.font_body.up_to_multiple(e);
    const HdPx body_fits = m.row_h.scaled_down(kBodyRow).down_to_multiple(e);
    m.font_hero = m.font_hero.nearest_multiple(e);
    m.font_section = m.font_section.nearest_multiple(e);
    m.font_body = std::min(body_up, body_fits);
    m.font_title = m.font_body + e;
    m.font_caption = m.font_caption.nearest_multiple(e);
    m.font_small = m.font_small.nearest_multiple(e);
    return m;
}

[[nodiscard]] constexpr HdPx hd_art_pixel(const HdMetrics& snapped, PixelEm em) noexcept {
    constexpr std::int32_t kBevelThirds = 3;
    constexpr HdPx kOnePixel{1};
    if (em.is_vector())
        return kOnePixel;
    const HdPx frame = (snapped.card_pad + snapped.stroke) / kBevelThirds;
    return std::max(kOnePixel, std::min(em.font_pixel_at(snapped.font_body), frame));
}

}
