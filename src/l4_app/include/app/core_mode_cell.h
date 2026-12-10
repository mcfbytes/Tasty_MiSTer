// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/config/ini_scope.h"

namespace mister::app {

using CoreModeCell = xthread::Telemetry<svc::IniScope::VideoMode, SeatTag::Ui>;

}
