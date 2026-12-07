// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/staged_frame.h"

#include <type_traits>

namespace mister::app {

struct StagedFrameRoutes {
    template <class A>
    static constexpr bool routed = true;
};

struct StagedFrameStageRoutes {
    template <class A>
    static constexpr bool routed = std::is_same_v<A, StagedFrame::Mode>
        || std::is_same_v<A, StagedFrame::CoeffChunk>
        || std::is_same_v<A, StagedFrame::TableChunk>;
};

}
