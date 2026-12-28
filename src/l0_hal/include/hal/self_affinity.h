// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/thread_map.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::hal {

void adopt_placement(const ThreadMap& m, SeatTag seat) noexcept;

[[nodiscard]] Ex<void> widen_self_affinity() noexcept;

[[nodiscard]] Ex<void> restore_self_affinity() noexcept;

}
