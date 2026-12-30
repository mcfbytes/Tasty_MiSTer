// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proto/types.h"

namespace mister::app {

struct PreludeLevel {
    proto::BindGeneration core{};
    bool settled = false;
};

}
