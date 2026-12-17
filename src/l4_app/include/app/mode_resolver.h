// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include "app/types.h"
#include "app/video_ini.h"
#include "hal/pixel_clock_reach.h"
#include "infra/seat.h"
#include "svc/video/modeline.h"
#include "svc/video/pll_block.h"
#include "svc/video/stored_mode.h"
#include "svc/video/video_service.h"
#include "svc/video/video_timing.h"

namespace mister::app {

class ModeResolver {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct FamilyMode {
        bool configured = false;
        VideoModeIndex index = kVideoModeIndexCustom;
        svc::video::video_timing::StoredMode stored{};
        bool have_raw_pll = false;
        svc::video::PllBlock raw_pll{};
    };

    class Families {
    public:
        [[nodiscard]] FamilyMode& of(svc::video::VmodeFamily f) noexcept { return modes_[slot(f)]; }

        [[nodiscard]] const FamilyMode& of(svc::video::VmodeFamily f) const noexcept {
            return modes_[slot(f)];
        }

    private:
        [[nodiscard]] static constexpr std::size_t slot(svc::video::VmodeFamily f) noexcept {
            return static_cast<std::size_t>(f);
        }

        std::array<FamilyMode, 3> modes_{};
    };

    struct Facts {
        std::string_view spec{};
        const VideoIni& ini;
        const svc::video::VideoService& video;
        bool support_fhd = false;
        std::span<const std::byte> edid{};

        hal::PixelClockReach clock = hal::PixelClockReach::FollowsMode;
    };

    struct Resolved {
        Families families{};
        bool edid_dvi = false;
        std::optional<svc::video::Modeline> edid_preferred{};
        bool default_fell_back = false;
    };

    [[nodiscard]] static bool reads_edid(const Facts& f) noexcept;

    [[nodiscard]] static Resolved resolve(const Facts& f);
};

}
