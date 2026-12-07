// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "svc/video/video_timing.h"

namespace mister::svc {

class Vfs;

}

namespace mister::svc::video {

struct FilterSet;
struct ScalerSlot;

struct BuiltFilterSet {
    std::unique_ptr<FilterSet> set;
    ScalerSlots<bool> parsed{};
};

[[nodiscard]] BuiltFilterSet build_filter_set(const Vfs& vfs, const ScalerSlots<ScalerSlot>& slots);

}
