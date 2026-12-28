// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/input/joycon_pairs.h"

namespace mister::app::input {

using JoyConAskCell = xthread::Telemetry<svc::input::JoyConAsk, SeatTag::Input>;

}
