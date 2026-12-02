// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/hd/hd_canvas.h"

#include <algorithm>
#include <cstdint>

namespace mister::app::hd {

bool HdCanvas::wallpaper_edge(const HdOsdAsk& ask) const noexcept {
    return ask.bg == FrontEndBg::Wallpaper
        && (ask.bg != bg_seen_ || ask.ini_label != wallpaper_label_);
}

void HdCanvas::load_wallpaper(const HdOsdAsk& ask, infra::OptRef<const svc::Vfs> vfs) noexcept {
    TASTY_SEAT_BODY(HdCanvas);
    wallpaper_label_ = ask.ini_label;
    if (!vfs)
        return;
    wallpaper_.load(*vfs, ask.ini_label.view());
}

bool HdCanvas::repaint_owed(const HdOsdAsk& ask) const noexcept {
    if (ask.bg != bg_seen_ || ask.idle != idle_seen_ || ask.shows != shows_seen_)
        return true;
    return logo_.move_due(ask.idle, now_());
}

void HdCanvas::paint(PxPlane canvas, const HdOsdAsk& ask, const HdTheme& theme) noexcept {
    TASTY_SEAT_BODY(HdCanvas);
    bg_seen_ = ask.bg;
    idle_seen_ = ask.idle;
    shows_seen_ = ask.shows;
    const FrontEndPattern* pattern = pattern_for_(ask.bg);
    if (!pattern) {
        const std::uint16_t fill = hd_pack565(theme.primary);
        std::fill(canvas.pixels.begin(), canvas.pixels.end(), fill);
        return;
    }
    const HdRect box = ask.surface.bounds();
    black_.paint(canvas, canvas.bounds());
    const bool dark = ask.idle == FrontEndIdle::Dark || ask.idle == FrontEndIdle::DarkLogo;
    if (!dark)
        pattern->paint(canvas, box);
    logo_.paint(canvas, box, ask.idle, logo_knobs_, now_());

    const HdRect lit = !dark
        ? box
        : (ask.idle == FrontEndIdle::DarkLogo ? logo_.dark_box().intersect(box) : HdRect{});
    curtain(canvas, lit, ask.idle);
}

os::RawMonotonicClock::time_point HdCanvas::now_() const noexcept {
    const os::RawMonotonicClock::time_point now = w_.clock.now();
    return now < os::RawMonotonicClock::time_point{} ? os::RawMonotonicClock::time_point{} : now;
}

const FrontEndPattern* HdCanvas::pattern_for_(FrontEndBg bg) const noexcept {
    switch (bg) {
        case FrontEndBg::None:
            return nullptr;
        case FrontEndBg::Wallpaper:
            return &wallpaper_;
        case FrontEndBg::HBars1:
            return &hbars1_;
        case FrontEndBg::HBars2:
            return &hbars2_;
        case FrontEndBg::VBars1:
            return &vbars1_;
        case FrontEndBg::VBars2:
            return &vbars2_;
        case FrontEndBg::Spectrum:
            return &spectrum_;
        case FrontEndBg::Black:
            return &black_;
    }
    return nullptr;
}

}
