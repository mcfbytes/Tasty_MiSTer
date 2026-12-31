// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <utility>

#include "app/hd/band_fade_pattern.h"
#include "app/hd/band_gradient_pattern.h"
#include "app/hd/black_pattern.h"
#include "app/hd/front_end_logo.h"
#include "app/hd/front_end_pattern.h"
#include "app/hd/hd_osd_ask.h"
#include "app/hd/hd_theme.h"
#include "app/hd/px_plane.h"
#include "app/hd/spectrum_pattern.h"
#include "app/hd/wallpaper_pattern.h"
#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/raw_monotonic_clock.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app::hd {

class HdCanvas {
    TASTY_SEAT_RESIDENT(HdOsd);

public:
    struct Wiring {
        const os::IClock& clock;
    };

    explicit HdCanvas(Wiring w) noexcept : w_(std::move(w)) {}

    HdCanvas(const HdCanvas&) = delete;
    HdCanvas& operator=(const HdCanvas&) = delete;
    HdCanvas(HdCanvas&&) = delete;
    HdCanvas& operator=(HdCanvas&&) = delete;

    void set_logo(FrontEndLogoKnobs knobs) noexcept { logo_knobs_ = knobs; }

    [[nodiscard]] bool wallpaper_edge(const HdOsdAsk& ask) const noexcept;

    void load_wallpaper(const HdOsdAsk& ask, infra::OptRef<const svc::Vfs> vfs) noexcept;

    [[nodiscard]] bool repaint_owed(const HdOsdAsk& ask) const noexcept;

    void paint(PxPlane canvas, const HdOsdAsk& ask, const HdTheme& theme) noexcept;

private:
    [[nodiscard]] const FrontEndPattern* pattern_for_(FrontEndBg bg) const noexcept;
    [[nodiscard]] os::RawMonotonicClock::time_point now_() const noexcept;

    Wiring w_;

    BandFadePattern<Axis::Horizontal> hbars1_{};
    BandGradientPattern<Axis::Horizontal> hbars2_{};
    BandFadePattern<Axis::Vertical> vbars1_{};
    BandGradientPattern<Axis::Vertical> vbars2_{};
    SpectrumPattern spectrum_{};
    BlackPattern black_{};
    WallpaperPattern wallpaper_{};
    svc::IniFileName wallpaper_ini_{};
    FrontEndLogo logo_{};
    FrontEndLogoKnobs logo_knobs_{};

    FrontEndBg bg_seen_ = FrontEndBg::None;
    FrontEndIdle idle_seen_ = FrontEndIdle::Awake;
    HdOsdShows shows_seen_ = HdOsdShows::Menu;
};

}
