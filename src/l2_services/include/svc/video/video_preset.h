// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "svc/video/filter_store.h"
#include "svc/video/gamma_curve.h"
#include "svc/video/shadow_mask_cfg.h"
#include "svc/video/video_timing.h"

namespace mister::svc::video {

struct VideoFilterModel {
    ScalerSlots<ScalerSlot> scaler{};
    GammaCfg gamma{};
    ShadowMaskCfg mask{};
};

struct PresetTouched {
    bool scaler = false;
    bool gamma = false;
    bool mask = false;
};

struct PresetResult {
    VideoFilterModel model;
    PresetTouched touched;
};

[[nodiscard]] PresetResult apply_video_preset(std::string_view text, const VideoFilterModel& base);

}
