// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/done_marks.h"

namespace mister::app::recents {

using UiWriteMarks = xthread::DoneMarks<SeatTag::Ui, SeatTag::Io>;

}
