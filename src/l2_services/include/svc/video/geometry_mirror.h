// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "svc/video/scaling_policy.h"
#include "svc/video/video_sample.h"

namespace mister::svc::video {

struct GeometryMirror {
    ResWord last_res{};
    FbParCrc last_fb_crc{};
    bool vi_seen = false;
    VideoSample last{};
};

}
