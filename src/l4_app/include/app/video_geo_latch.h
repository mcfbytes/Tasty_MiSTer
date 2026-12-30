// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/types.h"
#include "svc/video/video_sample.h"

namespace mister::app {

struct VideoGeoLatch {
    svc::video::VideoSample sample{};
    CoreEdgeSeq core_seq{};
    ResendSeq filter_seq{};
    ResendSeq scaling_seq{};
};

}
