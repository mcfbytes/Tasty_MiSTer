// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/config_snapshot.h"

namespace mister::app {

enum class VideoOverlay : std::uint8_t { None, Trial, Rescue };

struct VideoIniSnapshot {
    svc::ConfigSnapshot cfg{};
    VideoOverlay overlay = VideoOverlay::None;
};

using VideoIniCell = xthread::Telemetry<VideoIniSnapshot, SeatTag::Main>;

}
