// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>

namespace mister::fw {

enum class StopAct : std::uint8_t {
    LatchAndWakeMain,
    OwnerDisposition,
    AsStarted,
};

struct StopSignalRow {
    int signal;
    StopAct act;
};

using StopSet = std::span<const StopSignalRow>;

}
