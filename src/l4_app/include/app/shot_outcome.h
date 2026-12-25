// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/shot_name.h"

namespace mister::app {

enum class ShotVerdict : std::uint8_t { Pending, Written, Failed, Exists };

struct ShotOutcome {
    ShotVerdict verdict = ShotVerdict::Pending;
    ShotName name{};
};

}
