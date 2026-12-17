// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/mode_resolver.h"

#include <cstddef>
#include <string_view>
#include <variant>

#include "svc/video/edid_mode.h"
#include "svc/video/parsed_mode.h"
#include "svc/video/preset_pick.h"
#include "svc/video/video_service.h"
#include "svc/video/video_timing.h"

namespace mister::app {

namespace {

constexpr VideoModeIndex kPreset1080p60 = VideoModeIndex::from_preset(svc::video::kPreset1080p60);

struct One {
    ModeResolver::FamilyMode mode{};
    bool fell_back = false;
};

One resolve_one(const svc::video::VideoService& video, std::string_view spec, bool full_hd) {
    One out{};
    if (!spec.empty()) {
        if (auto parsed = video.parse_mode(spec)) {
            out.mode.stored = svc::video::video_timing::store_mode(
                *parsed,
                {.full_hd = full_hd, .pixel_repeat = video.supports_pr()}
            );
            if (const auto* pick = std::get_if<svc::video::video_timing::PresetPick>(&*parsed)) {
                out.mode.index = VideoModeIndex::from_preset(pick->index);
            } else {
                const auto& custom = std::get<svc::video::video_timing::CustomMode>(*parsed);
                if (custom.raw_pll) {
                    out.mode.have_raw_pll = true;
                    out.mode.raw_pll = *custom.raw_pll;
                }
            }
            out.mode.configured = out.mode.stored.explicitly_requested
                || out.mode.stored.fully_custom;
            return out;
        }
    }
    out.fell_back = true;
    out.mode.stored = svc::video::video_timing::preset_fallback(
        {.full_hd = full_hd, .pixel_repeat = video.supports_pr()}
    );
    constexpr VideoModeIndex kPresetDefault{0};
    out.mode.index = full_hd ? kPreset1080p60 : kPresetDefault;
    return out;
}

}

static_assert(
    static_cast<std::size_t>(svc::video::VmodeFamily::Ntsc) + 1u == 3u,
    "ModeResolver::Families holds one FamilyMode per VmodeFamily"
);

bool ModeResolver::reads_edid(const Facts& f) noexcept {
    return f.clock == hal::PixelClockReach::FollowsMode
        && !f.ini.direct_video
        && f.spec.empty()
        && f.ini.spec_pal.empty()
        && f.ini.spec_ntsc.empty();
}

ModeResolver::Resolved ModeResolver::resolve(const Facts& f) {
    Resolved r{};

    if (f.clock == hal::PixelClockReach::FixedAtRow) {
        FamilyMode& def = r.families.of(svc::video::VmodeFamily::Default);
        def.configured = true;
        def.index = kPreset1080p60;
        def.stored = svc::video::video_timing::preset_fallback({.full_hd = true});
        return r;
    }
    if (f.ini.direct_video) {
        constexpr std::size_t kPresetDefault = 0;
        constexpr std::size_t kPresetPal240 = 2;
        std::size_t idx = f.ini.menu_pal ? kPresetPal240 : kPresetDefault;
        if (f.ini.forced_scandoubler)
            ++idx;
        const svc::video::PresetMode& p = svc::video::tvmodes()[idx];
        FamilyMode& def = r.families.of(svc::video::VmodeFamily::Default);
        def.configured = true;
        def.stored.mode = svc::video::video_timing::preset_modeline(p);
        return r;
    }
    const bool by_edid = reads_edid(f);
    r.edid_dvi = by_edid
        && f.ini.dvi_auto
        && svc::video::edid_sink(f.edid) == svc::video::EdidSink::Dvi;
    const bool full_hd = f.support_fhd || (by_edid && svc::video::edid_full_hd(f.edid));

    if (by_edid)
        r.edid_preferred = svc::video::edid_preferred_mode(f.edid);
    if (r.edid_preferred) {
        FamilyMode& def = r.families.of(svc::video::VmodeFamily::Default);
        def.configured = true;
        def.stored.mode = *r.edid_preferred;
        def.stored.fully_custom = true;
        return r;
    }
    const One first = resolve_one(f.video, f.spec, full_hd);
    r.families.of(svc::video::VmodeFamily::Default) = first.mode;
    r.default_fell_back = first.fell_back;
    r.families.of(
        svc::video::VmodeFamily::Pal
    ) = resolve_one(f.video, f.ini.spec_pal, full_hd).mode;
    r.families.of(
        svc::video::VmodeFamily::Ntsc
    ) = resolve_one(f.video, f.ini.spec_ntsc, full_hd).mode;
    return r;
}

}
