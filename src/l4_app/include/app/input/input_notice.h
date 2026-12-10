// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "svc/input/engine_types.h"

namespace mister::app::input {

struct InputNoticeRecord {
    infra::Tally seq{};
    svc::input::InputNotice notice{};
};

using InputNoticeCell = xthread::Telemetry<InputNoticeRecord, SeatTag::Input>;

}
