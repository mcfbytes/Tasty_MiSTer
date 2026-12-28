// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <concepts>
#include <cstdint>
#include <optional>
#include <string>

#include "hal/types.h"
#include "svc/video/adv7513_init_options.h"
#include "svc/config_snapshot.h"
#include "svc/video/cec_protocol.h"
#include "svc/video/dv1_spd.h"
#include "app/types.h"
#include "svc/video/modeline.h"
#include "svc/video/picture_regs.h"
#include "svc/video/scaling_policy.h"
#include "svc/video/vrr.h"
#include "svc/types.h"
#include "svc/video/yc_pars.h"
#include "svc/video/shadow_mask.h"
#include "svc/video/video_sample.h"

namespace mister::app {

enum class DviModeIni : std::uint8_t { Hdmi, Dvi, Auto };

[[nodiscard]] constexpr DviModeIni dvi_mode_of(std::uint8_t raw) noexcept {
    constexpr std::uint8_t kDvi = 1;
    constexpr std::uint8_t kAuto = 2;
    if (raw == kDvi)
        return DviModeIni::Dvi;
    if (raw == kAuto)
        return DviModeIni::Auto;
    return DviModeIni::Hdmi;
}

using AspectWords = std::array<hal::LinkWord, 2>;

struct AspectTerm {
    std::uint16_t v = 0;

    template <std::integral I>
    [[nodiscard]] static constexpr std::optional<AspectTerm> of(I n) noexcept {
        if (n < 1 || n > svc::video::AspectRaw::kValueMask)
            return std::nullopt;
        return AspectTerm{static_cast<std::uint16_t>(n)};
    }

    friend constexpr AspectWords aspect_words(AspectTerm num, AspectTerm den) noexcept {
        return {hal::LinkWord{num.v}, hal::LinkWord{den.v}};
    }

    friend constexpr bool operator==(AspectTerm, AspectTerm) = default;
};

struct AspectRatio {
    AspectTerm num{};
    AspectTerm den{};
    friend constexpr bool operator==(AspectRatio, AspectRatio) = default;
};

struct VfilterSeeds {
    std::string horz{};
    std::string vert{};
    std::string scan{};
    std::string ilace{};
    friend bool operator==(const VfilterSeeds&, const VfilterSeeds&) = default;
};

struct VideoIni {

    struct Force {
        bool replay = false;
        bool strict_direct_video = false;
        std::optional<VsyncAdjust> vsync{};

        bool core_framebuffer = false;
    };

    svc::video::Modeline::WireOptions wire{};
    svc::video::adv7513::InitOptions init{};
    svc::video::SpdQuirk spd_quirk = svc::video::SpdQuirk::Full;

    VfilterSeeds vfilter_seeds{};

    std::string preset_default{};
    std::string shmask_default{};
    svc::video::ShadowMaskMode shmask_mode_default = svc::video::ShadowMaskMode::None;

    std::string spec_pal{};
    std::string spec_ntsc{};
    VsyncAdjust vsync_adjust = VsyncAdjust::Off;
    double refresh_min = 0.0;
    double refresh_max = 0.0;
    bool direct_video = false;
    bool direct_video_asked = false;
    std::uint8_t direct_video_ini = 0;
    bool menu_pal = false;
    bool forced_scandoubler = false;

    bool dvi_auto = false;

    std::array<AspectRatio, 2> ar_cust{};

    svc::VscaleMode vscale_mode = svc::VscaleMode::Fit;
    svc::video::VscaleBorder vscale_border{};
    bool scanrate_lock = false;

    svc::video::VrrKnobs vrr{};

    svc::video::PictureKnobs picture{};

    svc::video::NtscMode ntsc_mode = svc::video::NtscMode::Ntsc;
    svc::video::YcOutput yc_output = svc::video::YcOutput::Off;

    svc::video::CecKnobs cec{};

    [[nodiscard]] bool same_output(const VideoIni& o) const noexcept;

    [[nodiscard]] bool same_filter_defaults(const VideoIni& o) const noexcept;

    [[nodiscard]] bool same_followers(const VideoIni& o) const noexcept;
};

[[nodiscard]] VideoIni parse_video_ini(
    const svc::ConfigSnapshot& snap,
    const VideoIni::Force& force
);

[[nodiscard]] constexpr std::array<hal::LinkWord, 4> ar_custom_words(
    const std::array<AspectRatio, 2>& ratios
) noexcept {
    const auto first = aspect_words(ratios[0].num, ratios[0].den);
    const auto second = aspect_words(ratios[1].num, ratios[1].den);
    return {first[0], first[1], second[0], second[1]};
}

}
