// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"
#include "svc/video/filter_store.h"
#include "svc/video/yc_pars.h"
#include "svc/types.h"
#include "svc/video/vscale_border.h"

namespace mister::svc::video {

enum class PlacePoll : std::uint8_t { Off, Watch, Hold };

struct ScalingPolicy {
    std::uint16_t scrw = 0;
    std::uint16_t scrh = 0;
    VscaleMode vscale_mode = VscaleMode::Fit;
    VscaleBorder vscale_border{};
    ScalerSlotMode filter_mode{};
    bool front_end = false;
    ScalerCaps scaler{};
    YcPars yc{};
    PlacePoll place = PlacePoll::Off;

    bool fb_par_every_pass = false;

    bool direct_video_held_off = false;

    [[nodiscard]] constexpr bool steps_height() const noexcept {
        return vscale_mode != VscaleMode::Fit;
    }

    [[nodiscard]] constexpr bool scales_by_resolution() const noexcept {
        return vscale_mode >= VscaleMode::ResolutionCoreAspect;
    }
};

}
