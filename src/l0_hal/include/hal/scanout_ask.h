// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/scanout_mode.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::hal {

using ScanoutAsk = std::optional<ScanoutMode>;

using ScanoutAskCell = xthread::Telemetry<ScanoutAsk, SeatTag::Ui>;

}
