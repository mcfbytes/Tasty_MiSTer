// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_ini.h"

#include <array>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string_view>
#include <tuple>

#include "infra/percent.h"

namespace mister::app {

namespace {

enum class DviModeIni : std::uint8_t { Hdmi, Dvi, Auto };

DviModeIni dvi_mode_of(const svc::ConfigSnapshot& snap) noexcept {
    constexpr std::uint8_t kDvi = 1;
    constexpr std::uint8_t kAuto = 2;
    if (snap.values().dvi_mode == kDvi)
        return DviModeIni::Dvi;
    if (snap.values().dvi_mode == kAuto)
        return DviModeIni::Auto;
    return DviModeIni::Hdmi;
}

VsyncAdjust vsync_adjust_of(const svc::ConfigSnapshot& snap) noexcept {
    constexpr std::uint8_t kOff = 0;
    constexpr std::uint8_t kMatch = 1;
    if (snap.values().vsync_adjust == kOff)
        return VsyncAdjust::Off;
    if (snap.values().vsync_adjust == kMatch)
        return VsyncAdjust::Match;
    return VsyncAdjust::LowLag;
}

svc::video::adv7513::HdrMode hdr_mode_of(const svc::ConfigSnapshot& snap) noexcept {
    constexpr std::uint8_t kOff = 0;
    constexpr std::uint8_t kHlg = 1;
    if (snap.values().hdr == kOff)
        return svc::video::adv7513::HdrMode::Off;
    if (snap.values().hdr == kHlg)
        return svc::video::adv7513::HdrMode::Hlg;
    return svc::video::adv7513::HdrMode::DciP3;
}

[[nodiscard]] svc::video::ShadowMaskMode shmask_mode_of(const svc::ConfigSnapshot& snap) noexcept {
    const std::array<std::byte, 1> mode{std::byte{snap.values().shmask_mode_default}};
    const auto cfg = svc::video::decode_shadow_mask_cfg(mode);
    return cfg ? cfg->mode : svc::video::ShadowMaskMode::None;
}

[[nodiscard]] AspectRatio aspect_ratio_of(const char* text) noexcept {
    unsigned num = 0;
    unsigned den = 0;
    if (text[0] == '\0' || std::sscanf(text, "%u:%u", &num, &den) != 2)
        return AspectRatio{};
    const auto numerator = AspectTerm::of(num);
    const auto denominator = AspectTerm::of(den);
    if (!numerator || !denominator)
        return AspectRatio{};
    return AspectRatio{*numerator, *denominator};
}

[[nodiscard]] std::optional<svc::video::VrrHz> vrr_hz_of(float hz) noexcept {
    if (!(hz >= 1.0f))
        return std::nullopt;
    return svc::video::VrrHz::of(static_cast<std::uint32_t>(hz));
}

[[nodiscard]] svc::video::VrrKnobs vrr_knobs_of(const svc::ConfigSnapshot& snap) noexcept {
    return svc::video::VrrKnobs{
        .mode = svc::video::vrr_mode_of(snap.values().vrr_mode),
        .vesa_rate = svc::video::VrrHz::of(snap.values().vrr_vesa_framerate),
        .refresh_min = vrr_hz_of(snap.values().refresh_min),
        .refresh_max = vrr_hz_of(snap.values().refresh_max)
    };
}

constexpr std::array kVscaleModes{
    svc::VscaleMode::Fit,
    svc::VscaleMode::Integer,
    svc::VscaleMode::HalfStep,
    svc::VscaleMode::QuarterStep,
    svc::VscaleMode::ResolutionCoreAspect,
    svc::VscaleMode::ResolutionDisplayAspect
};

[[nodiscard]] svc::VscaleMode vscale_mode_of(const svc::ConfigSnapshot& snap) noexcept {
    const std::size_t i = snap.values().vscale_mode;
    return i < kVscaleModes.size() ? kVscaleModes[i] : svc::VscaleMode::Fit;
}

[[nodiscard]] svc::video::PictureKnobs picture_knobs_of(const svc::ConfigSnapshot& snap) noexcept {
    svc::video::PictureKnobs k{};
    const auto& v = snap.values();
    if (const auto p = infra::Percent::of(v.video_brightness))
        k.colour.brightness = *p;
    if (const auto p = infra::Percent::of(v.video_contrast))
        k.colour.contrast = *p;
    if (const auto p = infra::Percent::of(v.video_saturation))
        k.colour.saturation = *p;
    if (const auto h = svc::video::HueDegrees::of(v.video_hue))
        k.colour.hue = *h;
    k.colour.gain_offset = svc::video::GainOffset::parse(std::string_view{v.video_gain_offset});
    if (const auto n = svc::video::Nits::of(v.hdr_max_nits))
        k.hdr_levels.max = *n;
    if (const auto n = svc::video::Nits::of(v.hdr_avg_nits))
        k.hdr_levels.average = *n;
    return k;
}

[[nodiscard]] svc::video::YcOutput yc_output_of(const svc::ConfigSnapshot& snap) noexcept {
    switch (vga_mode_of(snap.values().vga_mode_int).value_or(VgaMode::Rgb)) {
        case VgaMode::SVideo:
            return svc::video::YcOutput::SVideo;
        case VgaMode::Cvbs:
            return svc::video::YcOutput::Composite;
        case VgaMode::Subcarrier:
            return svc::video::YcOutput::SubcarrierOnly;
        case VgaMode::Rgb:
        case VgaMode::YPbPr:
            break;
    }
    return svc::video::YcOutput::Off;
}

[[nodiscard]] svc::video::CecKnobs cec_knobs_of(const svc::ConfigSnapshot& snap) noexcept {
    const auto& v = snap.values();

    const std::optional<svc::video::CecClock> clock = svc::video::CecClock::of(v.hdmi_cec_clock);
    return svc::video::CecKnobs{
        .enabled = v.hdmi_cec != 0 && clock.has_value(),
        .sleep_with_display = v.hdmi_cec_sleep != 0,
        .wake_on_input = v.hdmi_cec_wake != 0,
        .remote_keys = v.hdmi_cec_input_mode != 0,
        .claim_at_boot = v.hdmi_cec_power_on != 0,
        .clock = clock.value_or(svc::video::CecClock{})
    };
}

[[nodiscard]] auto init_key(const svc::video::adv7513::InitOptions& o) noexcept {
    return std::tie(
        o.hdmi_game_mode,
        o.hdr,
        o.hdmi_limited,
        o.ypbpr,
        o.dvi_mode,
        o.hdmi_audio_96k,
        o.has_hdmi_int
    );
}

[[nodiscard]] auto wire_key(const svc::video::Modeline::WireOptions& o) noexcept {
    return std::tie(o.use_vrr, o.vsync_align, o.direct_video);
}

}

VideoIni parse_video_ini(const svc::ConfigSnapshot& snap, const VideoIni::Force& force) {
    VideoIni ini{};

    ini.direct_video_ini = svc::wire_of(svc::direct_video_resolved(snap));

    const bool dv_on = ini.direct_video_ini != 0 && !(force.replay && !force.strict_direct_video);
    ini.wire.direct_video = dv_on;
    ini.spd_quirk = svc::video::spd_quirk_of(svc::video::SpdQuirkIni{snap.values().spd_quirk});

    for (std::size_t i = 0; i < ini.ar_cust.size(); ++i)
        ini.ar_cust[i] = aspect_ratio_of(snap.values().custom_aspect_ratio[i]);

    ini.vfilter_seeds.horz = snap.values().vfilter_default;
    ini.vfilter_seeds.vert = snap.values().vfilter_vertical_default;
    ini.vfilter_seeds.scan = snap.values().vfilter_scanlines_default;
    ini.vfilter_seeds.ilace = snap.values().vfilter_interlace_default;
    ini.preset_default = snap.values().preset_default;
    ini.shmask_default = snap.values().shmask_default;
    ini.shmask_mode_default = shmask_mode_of(snap);

    ini.spec_pal = snap.values().video_mode_pal;
    ini.spec_ntsc = snap.values().video_mode_ntsc;
    ini.menu_pal = snap.values().menu_pal != 0;
    ini.forced_scandoubler = snap.values().forced_scandoubler != 0;
    ini.direct_video = dv_on;
    ini.vsync_adjust = vsync_adjust_of(snap);

    if (ini.direct_video)
        ini.vsync_adjust = VsyncAdjust::Off;
    if (force.vsync && !ini.direct_video) {
        ini.vsync_adjust = *force.vsync;
        ini.wire.vsync_align = false;
    } else {
        ini.wire.vsync_align = (ini.vsync_adjust == VsyncAdjust::LowLag);
    }
    ini.refresh_min = snap.values().refresh_min;
    ini.refresh_max = snap.values().refresh_max;

    ini.init.hdmi_game_mode = snap.values().hdmi_game_mode != 0;
    ini.init.hdr = hdr_mode_of(snap);
    ini.init.hdmi_limited = svc::video::adv7513::hdmi_range_of(snap.values().hdmi_limited);
    ini.init.ypbpr = (vga_mode_of(snap.values().vga_mode_int) == VgaMode::YPbPr)
        && ini.direct_video
        && ini.direct_video_ini == 1;
    const DviModeIni dvi = dvi_mode_of(snap);
    ini.init.dvi_mode = dvi == DviModeIni::Dvi;
    ini.dvi_auto = dvi == DviModeIni::Auto;
    ini.init.hdmi_audio_96k = snap.values().hdmi_audio_96k != 0;

    ini.init.has_hdmi_int = false;

    ini.vscale_mode = vscale_mode_of(snap);
    ini.vscale_border = svc::video::VscaleBorder{snap.values().vscale_border};
    ini.scanrate_lock = snap.values().scanrate_lock != 0;
    ini.vrr = vrr_knobs_of(snap);
    ini.picture = picture_knobs_of(snap);
    ini.ntsc_mode = svc::video::ntsc_mode_of(snap.values().ntsc_mode);
    ini.yc_output = yc_output_of(snap);
    ini.cec = cec_knobs_of(snap);
    return ini;
}

bool VideoIni::same_output(const VideoIni& o) const noexcept {
    return wire_key(wire) == wire_key(o.wire)
        && init_key(init) == init_key(o.init)
        && spd_quirk == o.spd_quirk
        && spec_pal == o.spec_pal
        && spec_ntsc == o.spec_ntsc
        && vsync_adjust == o.vsync_adjust
        && refresh_min == o.refresh_min
        && refresh_max == o.refresh_max
        && direct_video == o.direct_video
        && direct_video_ini == o.direct_video_ini
        && menu_pal == o.menu_pal
        && forced_scandoubler == o.forced_scandoubler
        && dvi_auto == o.dvi_auto
        && ar_cust == o.ar_cust
        && vscale_mode == o.vscale_mode
        && vscale_border == o.vscale_border
        && scanrate_lock == o.scanrate_lock
        && vrr == o.vrr;
}

bool VideoIni::same_followers(const VideoIni& o) const noexcept {
    return picture == o.picture
        && ntsc_mode == o.ntsc_mode
        && yc_output == o.yc_output
        && cec == o.cec;
}

bool VideoIni::same_filter_defaults(const VideoIni& o) const noexcept {
    return vfilter_seeds == o.vfilter_seeds
        && preset_default == o.preset_default
        && shmask_default == o.shmask_default
        && shmask_mode_default == o.shmask_mode_default;
}

}
