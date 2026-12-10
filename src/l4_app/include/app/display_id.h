// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/video/known_dac.h"

namespace mister::app {

using DisplayIdCell = xthread::Telemetry<svc::video::DisplayId, SeatTag::Ui>;

}
