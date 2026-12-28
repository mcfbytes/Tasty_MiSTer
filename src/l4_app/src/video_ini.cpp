// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_ini.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <tuple>

#include "infra/stock_scan.h"

namespace mister::app {

namespace {

VsyncAdjust vsync_adjust_of(const svc::ConfigSnapshot& snap) noexcept {
    constexpr std::uint8_t kOff = 0;
    constexpr std::uint8_t kMatch = 1;
    if (snap.vsync_adjust_ini() == kOff)
        return VsyncAdjust::Off;
    if (snap.vsync_adjust_ini() == kMatch)
        return VsyncAdjust::Match;
    return VsyncAdjust::LowLag;
}

svc::video::adv7513::HdrMode hdr_mode_of(const svc::ConfigSnapshot& snap) noexcept {
    constexpr std::uint8_t kOff = 0;
    constexpr std::uint8_t kHlg = 1;
    if (snap.hdr_ini() == kOff)
        return svc::video::adv7513::HdrMode::Off;
    if (snap.hdr_ini() == kHlg)
        return svc::video::adv7513::HdrMode::Hlg;
    return svc::video::adv7513::HdrMode::DciP3;
}

[[nodiscard]] svc::video::ShadowMaskMode shmask_mode_of(const svc::ConfigSnapshot& snap) noexcept {
    const std::array<std::byte, 1> mode{std::byte{snap.shmask_mode_default_ini()}};
    const auto cfg = svc::video::decode_shadow_mask_cfg(mode);
    return cfg ? cfg->mode : svc::video::ShadowMaskMode::None;
}

[[nodiscard]] AspectRatio aspect_ratio_of(std::string_view text) noexcept {

    const std::string_view read = text.substr(0, svc::ConfigSnapshot::kAspectTextBytes - 1);
    std::array<std::uint32_t, 2> terms{};
    if (infra::stock_scan::scan_u32s(read, ':', terms) != terms.size())
        return AspectRatio{};
    const auto numerator = AspectTerm::of(terms[0]);
    const auto denominator = AspectTerm::of(terms[1]);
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
        .mode = svc::video::vrr_mode_of(snap.vrr_mode_ini()),
        .vesa_rate = svc::video::VrrHz::of(snap.vrr_vesa_framerate_ini()),
        .refresh_min = vrr_hz_of(snap.refresh_min_ini()),
        .refresh_max = vrr_hz_of(snap.refresh_max_ini())
    };
}

[[nodiscard]] svc::video::PictureKnobs picture_knobs_of(const svc::ConfigSnapshot& snap) noexcept {
    svc::video::PictureKnobs k{};
    if (const auto p = snap.video_brightness())
        k.colour.brightness = *p;
    if (const auto p = snap.video_contrast())
        k.colour.contrast = *p;
    if (const auto p = snap.video_saturation())
        k.colour.saturation = *p;
    if (const auto h = svc::video::HueDegrees::of(snap.video_hue_ini()))
        k.colour.hue = *h;
    k.colour.gain_offset = svc::video::GainOffset::parse(snap.video_gain_offset());
    if (const auto n = svc::video::Nits::of(snap.hdr_max_nits_ini()))
        k.hdr_levels.max = *n;
    if (const auto n = svc::video::Nits::of(snap.hdr_avg_nits_ini()))
        k.hdr_levels.average = *n;
    return k;
}

[[nodiscard]] svc::video::YcOutput yc_output_of(const svc::ConfigSnapshot& snap) noexcept {
    switch (vga_mode_of(snap.vga_mode_ini()).value_or(VgaMode::Rgb)) {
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

    const std::optional<svc::video::CecClock> clock = svc::video::CecClock::of(
        snap.hdmi_cec_clock_ini()
    );
    return svc::video::CecKnobs{
        .enabled = snap.hdmi_cec() && clock.has_value(),
        .sleep_with_display = snap.hdmi_cec_sleep(),
        .wake_on_input = snap.hdmi_cec_wake(),
        .remote_keys = snap.hdmi_cec_input_mode(),
        .claim_at_boot = snap.hdmi_cec_power_on(),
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

    const bool asked = ini.direct_video_ini != 0 && !(force.replay && !force.strict_direct_video);
    const bool dv_on = asked && !force.core_framebuffer;
    ini.direct_video_asked = asked;
    ini.wire.direct_video = dv_on;
    ini.spd_quirk = svc::video::spd_quirk_of(svc::video::SpdQuirkIni{snap.spd_quirk_ini()});

    const svc::ConfigSnapshot::AspectTexts aspect_texts = snap.custom_aspect_ratios();
    for (std::size_t i = 0; i < ini.ar_cust.size(); ++i)
        ini.ar_cust[i] = aspect_ratio_of(aspect_texts[i]);

    ini.vfilter_seeds.horz = snap.vfilter_default();
    ini.vfilter_seeds.vert = snap.vfilter_vertical_default();
    ini.vfilter_seeds.scan = snap.vfilter_scanlines_default();
    ini.vfilter_seeds.ilace = snap.vfilter_interlace_default();
    ini.preset_default = snap.preset_default();
    ini.shmask_default = snap.shmask_default();
    ini.shmask_mode_default = shmask_mode_of(snap);

    ini.spec_pal = snap.video_mode_pal();
    ini.spec_ntsc = snap.video_mode_ntsc();
    ini.menu_pal = snap.menu_pal();
    ini.forced_scandoubler = snap.forced_scandoubler();
    ini.direct_video = dv_on;
    ini.vsync_adjust = vsync_adjust_of(snap);

    if (asked)
        ini.vsync_adjust = VsyncAdjust::Off;
    if (force.vsync && !asked) {
        ini.vsync_adjust = *force.vsync;
        ini.wire.vsync_align = false;
    } else {
        ini.wire.vsync_align = (ini.vsync_adjust == VsyncAdjust::LowLag);
    }
    ini.refresh_min = snap.refresh_min_ini();
    ini.refresh_max = snap.refresh_max_ini();

    ini.init.hdmi_game_mode = snap.hdmi_game_mode();
    ini.init.hdr = hdr_mode_of(snap);
    ini.init.hdmi_limited = svc::video::adv7513::hdmi_range_of(snap.hdmi_limited_ini());
    ini.init.ypbpr = (vga_mode_of(snap.vga_mode_ini()) == VgaMode::YPbPr)
        && ini.direct_video
        && ini.direct_video_ini == 1;
    const DviModeIni dvi = dvi_mode_of(snap.dvi_mode_ini());
    ini.init.dvi_mode = dvi == DviModeIni::Dvi;
    ini.dvi_auto = dvi == DviModeIni::Auto;
    ini.init.hdmi_audio_96k = snap.hdmi_audio_96k();

    ini.init.has_hdmi_int = false;

    ini.vscale_mode = snap.vscale_mode();
    ini.vscale_border = svc::video::VscaleBorder{snap.vscale_border_ini()};
    ini.scanrate_lock = snap.scanrate_lock();
    ini.vrr = vrr_knobs_of(snap);
    ini.picture = picture_knobs_of(snap);
    ini.ntsc_mode = svc::video::ntsc_mode_of(snap.ntsc_mode_ini());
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
        && direct_video_asked == o.direct_video_asked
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
