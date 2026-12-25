// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::hal {

enum class LoadRefusal : std::uint8_t {
    ScanoutNotIdle,
    DdrNotIdle,
    ViewOut,
    ForeignFabric,
    CoreRamFailed,
    CoreRamTimeout,
    MarkersUnreadable,
    LaterLoadUnsettled,
    InheritedUnproven,
    MarkerNotWritten,
};

}
