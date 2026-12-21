// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/input/held_keys.h"

namespace mister::app::input {

using HeldKeysCell = xthread::Telemetry<svc::input::HeldKeys, SeatTag::Input>;

}
