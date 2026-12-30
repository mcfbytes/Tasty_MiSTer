// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/types.h"
#include "proto/types.h"

namespace mister::app {

struct BoundCore {
    proto::BindGeneration gen{};
    CoreEdgeSeq core_seq{};
};

}
